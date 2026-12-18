#include "ui/ZhCn.h"
#include "ui/MainWindow.h"
#include "ui/WhatsNew.h"
#include "ui/AutomationSettings.h"
#include "AppLogging.h"
#include "persistence/ProjectStore.h"
#include "imaging/wic_codec.h"
#include "imaging/psd/PsdWriter.h"
#include "imaging/onnx_subject_provider.h"
#include "core/DocumentExport.h"
#include "CompositorVersion.h"
#include <QTemporaryDir>
#include <QFileInfo>
#include <QApplication>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <QMessageBox>
#include <QTextStream>

#ifdef COMPOSITOR_PORTABLE
#include <QSettings>
#include <QTemporaryFile>
#include "update/ReleaseCheck.h"

namespace {
bool preparePortableProfile(const QString& directory) {
    // Derive the profile from the executable, even for shortcuts with a different working directory.
    if(!QDir().mkpath(directory))return false;
    QTemporaryFile probe(directory+"/write-XXXXXX");
    if(!probe.open())return false;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    for(const auto scope:{QSettings::UserScope,QSettings::SystemScope})
        QSettings::setPath(QSettings::IniFormat,scope,directory);
    QSettings settings;
    if(!settings.contains("updates/automatic"))
        compositor::update::setAutomaticChecksEnabled(settings,false);
    return settings.status()==QSettings::NoError && settings.isWritable();
}
}
#endif

int main(int argc,char**argv){
    QApplication app(argc,argv);app.setApplicationName("Compositor");app.setOrganizationName("Compositor Windows");app.setApplicationVersion(COMPOSITOR_VERSION_STRING);
#ifdef COMPOSITOR_PORTABLE
    const auto data=QCoreApplication::applicationDirPath()+"/Data";
    // Automated UI exercises supply an isolated QSettings directory below.
    if(!app.arguments().contains("--ui-test")&&!preparePortableProfile(data)){
        const auto message=QString("无法将便携版设置写入 %1。请将整个压缩包解压到有写入权限的目录后重试。").arg(QDir::toNativeSeparators(data));
        if(app.arguments().size()==1)QMessageBox::critical(nullptr,"Compositor 便携版",message);
        else QTextStream(stderr)<<message<<Qt::endl;
        return 2;
    }
    app.setProperty("portableBuild",true);
    compositor::logging::install(data);
#else
    compositor::logging::install();
    compositor::logging::trace(QString("startup executable=%1 arguments=%2")
        .arg(QCoreApplication::applicationFilePath(),app.arguments().join(" | ")));
#endif
    compositor::zh::initialize(app);
    app.setProperty("manualUpdatesOnly", true);
    const auto args=app.arguments();
    if(args.contains("--check-release-notes"))return compositor::ui::installedReleaseNotes().empty()?2:0;
    if(args.contains("--update-health-check")){
        try{
            auto model=QApplication::applicationDirPath()+"/models/birefnet-lite.onnx";
            if(!QFileInfo::exists(model)||!QFileInfo::exists(QApplication::applicationDirPath()+"/shaders/BrushCoverage.hlsl"))throw std::runtime_error("Packaged model or shader is missing");
            compositor::imaging::OnnxSubjectProvider provider(std::filesystem::path(model.toStdWString()));
            compositor::imaging::RgbaImage image{2,2,8,std::vector<uint8_t>(16,255)};
            provider.healthCheck();
            QTemporaryDir directory;if(!directory.isValid())throw std::runtime_error("No writable temporary directory");
            auto path=std::filesystem::path((directory.path()+"/check.png").toStdWString());compositor::imaging::WicCodec::encode(path,image,{});auto decoded=compositor::imaging::WicCodec::decode(path);if(decoded.image.pixels!=image.pixels)throw std::runtime_error("Image codec health check failed");
            return 0;
        }catch(const std::exception&e){QTextStream(stderr)<<e.what()<<Qt::endl;return 2;}
    }
    if(args.contains("--render-project")){
        try{
            int input=args.indexOf("--render-project"),output=args.indexOf("--output");
            if(input+1>=args.size()||output<0||output+1>=args.size())throw std::runtime_error("Usage: Compositor --render-project project.comp --output result.png|result.psd");
            compositor::ProjectStore store(compositor::makeWicProjectCodec());auto opened=store.load(std::filesystem::path(args[input+1].toStdWString()));const auto&d=opened.document;
            if(args[output+1].endsWith(".psd",Qt::CaseInsensitive)){
                const auto warnings=compositor::imaging::writeLayeredPsd(d,args[output+1]);
                for(const auto& message:warnings)QTextStream(stderr)<<message<<Qt::endl;
                return 0;
            }
            compositor::imaging::ExportOptions options;options.dpi=d.resolution;
            compositor::imaging::StreamExportLimits limits;limits.previewWidth=limits.previewHeight=0;
            compositor::exportDocumentAtomic(d,std::filesystem::path(args[output+1].toStdWString()),options,limits);return 0;
        }catch(const std::exception&e){QTextStream(stderr)<<e.what()<<Qt::endl;return 2;}
    }
    // Declared before the window, which can still write settings while it is destroyed.
    std::unique_ptr<QTemporaryDir> automationSettings;
    try{automationSettings=compositor::ui::isolateAutomationSettings(args);}
    catch(const std::exception&e){QTextStream(stderr)<<e.what()<<Qt::endl;return 2;}
    compositor::MainWindow window(args.contains("--warp"));compositor::zh::localize(window);window.show();
    if(args.contains("--feasibility")&&!args.contains("--ui-test"))window.addFeasibilityDocument();
    if(args.contains("--ui-test")){
        int i=args.indexOf("--evidence");QString dir=i>=0&&i+1<args.size()?args[i+1]:"evidence/native-ui";QDir().mkpath(dir);
        window.addFeasibilityDocument();
        QTimer::singleShot(200,&app,[&,dir]{try{window.exerciseNativeUi(dir);compositor::zh::writeAudit(dir);app.exit(0);}catch(const std::exception&e){QFile error(dir+"/failure.txt");if(error.open(QIODevice::WriteOnly))error.write(e.what());app.exit(1);}});
    }else{
        QStringList paths;for(int i=1;i<args.size();++i)if(!args[i].startsWith("--"))paths.append(args[i]);
        QTimer::singleShot(0,&window,[&window,paths]{
            window.receiveDropPaths(paths);
#ifdef COMPOSITOR_PORTABLE
            // Open directly into the workspace. Release notes remain available via Help.
            window.startAutomaticUpdateChecks();
#else
            window.startWhatsNew([&window]{window.startAutomaticUpdateChecks();});
#endif
        });
    }
    return app.exec();
}
