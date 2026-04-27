#include <QApplication>
#include <QCoreApplication>
#include <QString>

#include "ui/MainWindow.h"
#include "ui/SubtitleOverlay.h"
#include "pipeline/SignalSlotPipeline.h"

int main(int argc, char *argv[]) {
    QCoreApplication::setOrganizationName(QStringLiteral("rtVideoSub"));
    QCoreApplication::setApplicationName(QStringLiteral("rtVideoSub"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1"));

    QApplication app(argc, argv);

    rtvs::SubtitleOverlay overlay;
    overlay.setSubtitle(
        QStringLiteral("rtVideoSub — 管线就绪"),
        QStringLiteral("rtVideoSub — Pipeline Ready"));
    overlay.show();

    rtvs::pipeline::ISubtitlePipeline* pipeline = new rtvs::pipeline::SignalSlotPipeline();
    rtvs::MainWindow window;

    window.bindOverlay(&overlay);
    window.bindPipeline(pipeline);
    window.show();

    return app.exec();
}
