#include "MainWindow.h"
#include "TelemetryTypes.h"

#include <QApplication>
#include <QFile>
#include <QStyleFactory>
#include <QTextStream>

namespace {

// 注册跨线程信号槽需要传递的自定义遥测结构体元类型
void registerTelemetryMetaTypes() {
    qRegisterMetaType<core::NodeHeartbeatData>("core::NodeHeartbeatData");
    qRegisterMetaType<core::ImuAttitudeData>("core::ImuAttitudeData");
    qRegisterMetaType<core::UltrasonicAlertData>("core::UltrasonicAlertData");
    qRegisterMetaType<core::IndustrialBusFrameData>("core::IndustrialBusFrameData");
    qRegisterMetaType<core::AudioStatusData>("core::AudioStatusData");
    qRegisterMetaType<core::AudioControlCommandData>("core::AudioControlCommandData");
    qRegisterMetaType<core::CameraFrameMetaData>("core::CameraFrameMetaData");
    qRegisterMetaType<core::LogLevel>("core::LogLevel");
    qRegisterMetaType<core::DataSourceMode>("core::DataSourceMode");
}

// 使用 Fusion 跨平台风格并加载工业暗色主题 QSS
void loadIndustrialDarkStyle(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFile qssFile(QStringLiteral(":/styles/industrial_dark.qss"));
    if (qssFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&qssFile);
        app.setStyleSheet(stream.readAll());
    }
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("IndustrialTelemetryHost"));
    app.setApplicationVersion(QStringLiteral("0.2.0"));
    app.setOrganizationName(QStringLiteral("IndustrialEdge"));

    registerTelemetryMetaTypes();
    loadIndustrialDarkStyle(app);

    ui::MainWindow mainWindow;
    mainWindow.show();

    return app.exec();
}
