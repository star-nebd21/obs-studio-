// 0  M0  Qt6 + NDK + Gradle
// M0  1GLES 3.x
#include "gles_probe.h"
#include "gl_share_probe.h"
#include "obs_smoke.h"

#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QScrollArea>
#include <QSysInfo>
#include <QThread>
#include <QDebug>
#include <QTextStream>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QString info;
    QTextStream ts(&info);
    ts << "OBS Android  -  0 (M0)\n"
       << "Qt    :" << qVersion() << "\n"
       << "CPU   :" << QSysInfo::currentCpuArchitecture() << "\n"
       << ":" << QSysInfo::prettyProductName() << "\n"
       << ":" << QSysInfo::kernelVersion();

    qDebug().noquote() << "M0-SHELL" << info.replace('\n', " | ");

    info += "\n\n" + runGlesProbe();
    info += "\n\n" + runObsSmoke();
    info += "\n\n" + runObsRenderSmoke();
    info += "\n\n" + runObsModuleSmoke();
    info += "\n\n" + runObsAudioSmoke();
    info += "\n\n" + runObsUsbSmoke();
    info += "\n\n" + runObsUsbHostSmoke();
    info += "\n\n" + runObsAudioHostSmoke();

    QMainWindow window;
    auto *label = new QLabel(info);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setContentsMargins(8, 8, 8, 8);

    auto *scroll = new QScrollArea(&window);
    scroll->setWidget(label);
    scroll->setWidgetResizable(true);
    window.setCentralWidget(scroll);
    window.setWindowTitle(QStringLiteral("OBS Android Shell"));
    window.resize(640, 360);
    window.show();

    /* S1swapchain  Android  surfaceCreated
     *  Activity  WindowManager    window.show()
     *  Qt  Qt  Android  UI
     *  */
    QThread *swapchainSmoke = QThread::create([label, info, &window]() {
        const QString result = runObsSwapchainSmoke();
        /* 3-2 W  EGL  GUI  eglMakeCurrent
         *  Qt Q  QOpenGLWidget GUI
         *  S1  S1  */
        const QString probeW = runGlShareProbe();
        QMetaObject::invokeMethod(
            label,
            [label, info, result, probeW, &window]() {
                const QString probeQ = runQtGlProbe(&window);
                label->setText(info + "\n\n" + result + "\n\n" + probeW + "\n\n" + probeQ);
            },
            Qt::QueuedConnection);
    });
    swapchainSmoke->setObjectName("obs-swapchain-smoke");
    swapchainSmoke->start();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, swapchainSmoke, [swapchainSmoke]() {
        swapchainSmoke->requestInterruption();
        swapchainSmoke->wait(8000); //
    });
    QObject::connect(swapchainSmoke, &QThread::finished, swapchainSmoke, &QObject::deleteLater);

    return app.exec();
}
