#include "ZhCn.h"
#include <QApplication>
#include <QAbstractButton>
#include <QActionEvent>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QFile>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QToolBar>
#include <QTranslator>
#include <QTreeWidget>

namespace compositor::zh {
namespace {
struct Pattern {
    QRegularExpression expression;
    QString target;
    QList<QString> slotsInOrder;
    QString prefix;
};
QHash<QString, QString> labels;
QList<Pattern> patterns;
QSet<QString> misses;
bool audit = false;
void load() {
    QFile file(":/locales/zh_CN.tsv");
    if (!file.open(QIODevice::ReadOnly)) return;
    const QRegularExpression placeholder("%[1-9][0-9]?");
    while (!file.atEnd()) {
        const auto line=QString::fromUtf8(file.readLine()).trimmed();
        int tab=line.indexOf('\t');
        if(tab<1) continue;
        const auto source=line.left(tab).replace("\\n","\n").replace("\\t","\t");
        const auto target=line.mid(tab+1).replace("\\n","\n").replace("\\t","\t");
        if (target.isEmpty()) continue;
        labels.insert(source,target);
        if(!source.contains(placeholder)) continue;
        // Match a complete formatted message. Never substitute inside captured paths or names.
        auto it=placeholder.globalMatch(source);
        QString expression="\\A",prefix;
        QList<QString> tokens;
        qsizetype end=0;
        while(it.hasNext()){
            const auto m=it.next();
            const auto literal=source.mid(end,m.capturedStart()-end);
            if(tokens.isEmpty())prefix=literal;
            expression+=QRegularExpression::escape(literal)+"(.+?)";
            tokens.append(m.captured());
            end=m.capturedEnd();
        }
        if(source.size()-2*tokens.size()<3)continue;
        expression+=QRegularExpression::escape(source.mid(end))+"\\z";
        const auto flags=source.contains('\n')?QRegularExpression::DotMatchesEverythingOption:QRegularExpression::NoPatternOption;
        patterns.append({QRegularExpression(expression,flags),target,tokens,prefix});
    }
    std::stable_sort(patterns.begin(),patterns.end(),[](const Pattern& a,const Pattern& b){
        return a.expression.pattern().size()>b.expression.pattern().size();
    });
}

QString lookup(const QString& key) {
    const auto found=labels.constFind(key);
    if(found!=labels.cend())return *found;
    if(key.endsWith("..."))return lookup(key.chopped(3)+QStringLiteral("…"));
    if(key.endsWith(QChar(0x2026)) || key.endsWith(':')){
        const auto base=labels.value(key.chopped(1));
        if(!base.isEmpty())return base+(key.endsWith(':')?QStringLiteral("："):QStringLiteral("…"));
    }
    if(key.contains('&')){
        auto plain=key;plain.remove('&');
        if(plain!=key) return lookup(plain);
    }
    return {};
}
QString translatePart(const QString& key) {
    const auto direct=lookup(key);
    if(!direct.isEmpty())return direct;
    if(key.size()>4096)return {};
    if(key.endsWith(" slider")){
        const auto name=lookup(key.chopped(7));
        if(!name.isEmpty())return name+"滑块";
    }
    if(key.endsWith(')')){
        int split=key.lastIndexOf(" (");
        if(split>0){
            auto base=lookup(key.left(split));
            if(!base.isEmpty())return base+key.mid(split);
        }
    }
    for (const auto& pat:patterns) {
        if(!pat.prefix.isEmpty()&&!key.startsWith(pat.prefix))continue;
        const auto match=pat.expression.match(key);
        if(!match.hasMatch())continue;
        QString output;
        static const QRegularExpression parameter("%[1-9][0-9]?");
        auto fields=parameter.globalMatch(pat.target);
        qsizetype start=0;
        while(fields.hasNext()){
            auto part=fields.next();
            output+=pat.target.mid(start,part.capturedStart()-start);
            const auto index=pat.slotsInOrder.indexOf(part.captured());
            if(index<0)return {};
            const auto value=match.captured(index+1);
            const bool command = key.startsWith("Undo ") || key.startsWith("Redo ") ||
                key.endsWith(" Adjustment") || key.contains(" (HRESULT ") || key.contains(" (Windows error ");
            output+=command?labels.value(value,value):value;
            start=part.capturedEnd();
        }
        return output+pat.target.mid(start);
    }
    return {};
}
class StandardText final:public QTranslator {
public:
    using QTranslator::QTranslator;
    bool isEmpty() const override {return false;}
    QString translate(const char* context,const char* source,const char*,int)const override{
        if(!context||!source||context[0]!='Q'||qstrcmp(context,"QShortcut")==0||
           qstrcmp(context,"QKeySequence")==0)return {};
        return lookup(QString::fromUtf8(source));
    }
};

template<typename F> void assign(const QString& raw,F set) {
    if(raw.isEmpty())return;
    const auto converted=text(raw);
    if(converted!=raw)set(converted);
}
void actionText(QAction* a){
    if(!a||a->isSeparator())return;
    // The menu for recently opened projects contains file names supplied by the user.
    if(!a->data().isValid()||a->data().typeId()!=QMetaType::QString||a->property("commandId").isValid())
        assign(a->text(),[a](const QString& s){a->setText(s);});
    assign(a->toolTip(),[a](const QString& s){a->setToolTip(s);});
    assign(a->statusTip(),[a](const QString& s){a->setStatusTip(s);});
}
void labelText(QWidget* widget) {
    if(auto* label=qobject_cast<QLabel*>(widget)){
        if(label->textFormat()!=Qt::RichText)
            assign(label->text(),[label](const QString& s){label->setText(s);});
    }else if(auto* button=qobject_cast<QAbstractButton*>(widget)){
        assign(button->text(),[button](const QString& s){button->setText(s);});
    }
}
void localizeWidget(QWidget* w){
    labelText(w);
    if(qobject_cast<QDialog*>(w)||qobject_cast<QDockWidget*>(w)||qobject_cast<QToolBar*>(w))
        assign(w->windowTitle(),[w](const QString& s){w->setWindowTitle(s);});
    assign(w->toolTip(),[w](const QString& s){w->setToolTip(s);});
    assign(w->statusTip(),[w](const QString& s){w->setStatusTip(s);});
    assign(w->accessibleName(),[w](const QString& s){w->setAccessibleName(s);});
    assign(w->accessibleDescription(),[w](const QString& s){w->setAccessibleDescription(s);});
    if(auto* edit=qobject_cast<QLineEdit*>(w))
        assign(edit->placeholderText(),[edit](const QString& s){edit->setPlaceholderText(s);});
    if(auto* group=qobject_cast<QGroupBox*>(w))
        assign(group->title(),[group](const QString& s){group->setTitle(s);});
    if(auto* tree=qobject_cast<QTreeWidget*>(w)){
        if(auto* h=tree->headerItem())for(int i=0;i<h->columnCount();++i)
            assign(h->text(i),[h,i](const QString& s){h->setText(i,s);});
    }
    if(qobject_cast<QMenu*>(w)||qobject_cast<QMenuBar*>(w)||qobject_cast<QToolBar*>(w))
        for(auto* a:w->actions())actionText(a);
}
class UiLanguage final:public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object,QEvent* e)override{
        if(!object->isWidgetType())return false;
        auto* w=static_cast<QWidget*>(object);
        switch(e->type()){
        case QEvent::Show:case QEvent::Polish:case QEvent::WindowTitleChange:
            localizeWidget(w);break;
        case QEvent::ToolTipChange:
            assign(w->toolTip(),[w](const QString& s){w->setToolTip(s);});break;
        case QEvent::ActionAdded:case QEvent::ActionChanged:
            if((qobject_cast<QMenu*>(w)||qobject_cast<QMenuBar*>(w)||qobject_cast<QToolBar*>(w))&&w->isVisible())
                actionText(static_cast<QActionEvent*>(e)->action());
            break;
        case QEvent::Paint:
            // Options, progress indicators and status messages also change while a panel is visible.
            labelText(w);break;
        default:break;
        }
        return false;
    }
};
}
QString text(const QString& raw){
    if(raw.isEmpty()||labels.isEmpty())return raw;
    const auto key=raw.trimmed();
    if(key.isEmpty())return raw;
    static const QRegularExpression latin("[A-Za-z]");
    if(!key.contains(latin))return raw;
    if(key.startsWith("Compositor Windows ")&&key.contains("便携版"))return raw;
    auto translated=translatePart(key);
    if(translated.isEmpty()){
        for(const QString& separator:QStringList{"\n","\t"," · ","  |  ",": "}){
            if(!key.contains(separator))continue;
            auto parts=key.split(separator);
            bool changed=false;
            for(auto& s:parts){
                auto localized=text(s);
                if(localized!=s){s=localized;changed=true;}
            }
            if(changed){translated=parts.join(separator);break;}
        }
    }
    if(translated.isEmpty()){
        static const QRegularExpression chinese("[\\x{4E00}-\\x{9FFF}]");
        if(audit&&key.size()<512&&!key.contains(chinese))misses.insert(key);
        return raw;
    }
    return QString(raw).replace(raw.indexOf(key),key.size(),translated);
}
void initialize(QApplication& app){
    load();
    audit=app.arguments().contains("--ui-test");
    app.installTranslator(new StandardText(&app));
}
void localize(QWidget& window) {
    // The original menu labels are used for command registration and menu assembly.
    // Only localize the completed window, then cover newly created dialogs and menus.
    if(labels.isEmpty())return;
    for(auto* a:window.findChildren<QAction*>())actionText(a);
    for(auto* w:window.findChildren<QWidget*>())localizeWidget(w);
    qApp->installEventFilter(new UiLanguage(qApp));
}
void writeAudit(const QString& directory){
    if(!audit)return;
    QFile file(directory+"/translation-audit.txt");
    if(file.open(QIODevice::WriteOnly)){
        auto lines=misses.values();lines.sort();file.write(lines.join('\n').toUtf8());
    }
}
}
