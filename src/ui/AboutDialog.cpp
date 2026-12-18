#include "AboutDialog.h"
#include "GlassDialog.h"
#include "LayerPanelTokens.h"
#include "ToolbarControls.h"
#include <QCoreApplication>
#include <QDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>

namespace compositor::ui {
namespace {
constexpr int aboutWidth = 520;
QString link(const QString& address, const QString& text) {
    return QString("<a style=\"color: %1; text-decoration: none;\" href=\"%2\">%3</a>").arg(layer_panel::accent, address, text);
}
// Paragraph spacing sits between paragraphs only, so nothing follows the last sentence.
QString aboutText() {
    const QStringList paragraphs{
        "基于 Robbie Tilton 的 Compositor 制作的 Windows 便携版。",
        "使用图层、蒙版、选区、画笔、调整和滤镜合成图像，也可移除背景、处理 RAW 照片、进行焦点堆栈，并保存可编辑的 .comp 工程。",
        "Windows 移植项目由 " + link("https://x.com/Cengokill", "@Cengokill") + " 维护。与 Mac 版的完整功能及工程互通性尚未验证。",
        link("https://github.com/robbietilton/Compositor", "Compositor 原始项目") + "<br>版权所有 © Wonder Assembly LLC，源代码采用 MIT 许可。",
        "本定制版本未经原作者背书。",
        "Qt 和其他依赖项的许可声明随软件包提供。"};
    QString text;
    for (const auto& paragraph : paragraphs)
        text += QString("<p style=\"margin: %1px 0 0 0;\">%2</p>").arg(text.isEmpty() ? 0 : 10).arg(paragraph);
    return text;
}
}
QDialog* openAboutDialog(QWidget* parent) {
    auto* dialog = new QDialog(parent);
    dialog->setObjectName("aboutDialog");
    dialog->setWindowTitle("About Compositor");
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(24, 22, 24, 20);
    layout->setSpacing(12);
    auto* heading = new QLabel("Compositor");
    heading->setProperty("glassHeading", true);
    auto label = "Compositor Windows " + QCoreApplication::applicationVersion();
    if (QCoreApplication::instance()->property("portableBuild").toBool())
        label += "（简体中文便携版）";
    auto* version = new QLabel(label);
    version->setObjectName("aboutVersion");
    version->setTextFormat(Qt::PlainText);
    // The version reads as part of the title, in the same ink.
    version->setStyleSheet(QString("color: %1;").arg(layer_panel::primary));
    auto* rule = new QFrame;
    rule->setProperty("glassRule", true);
    rule->setFixedHeight(1);
    layout->addWidget(heading);
    layout->addWidget(version);
    layout->addWidget(rule);
    auto* card = new QFrame;
    card->setObjectName("aboutCard");
    card->setProperty("glassCard", true);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(16, 14, 16, 14);
    auto* text = new QLabel(aboutText());
    text->setObjectName("aboutText");
    text->setWordWrap(true);
    text->setTextFormat(Qt::RichText);
    text->setTextInteractionFlags(Qt::TextBrowserInteraction);
    text->setOpenExternalLinks(true);
    cardLayout->addWidget(text);
    layout->addWidget(card);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* close = new QPushButton("OK");
    close->setObjectName("aboutClose");
    close->setDefault(true);
    close->setProperty("primary", true);
    markPill(close);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
    makeGlassDialog(dialog);
    // As tall as the wrapped text needs at this width: no spare room under the last sentence.
    dialog->setFixedSize(aboutWidth, dialog->layout()->totalHeightForWidth(aboutWidth));
    dialog->open();
    close->setFocus(Qt::OtherFocusReason);
    return dialog;
}
}
