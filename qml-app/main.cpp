// Запуск Main.qml на QPA-плагине qpassd1680.
// Требует софтверный рендер: QT_QUICK_BACKEND=software (плагин без OpenGL).
// QML ищется в исходниках проекта (путь зашит при сборке), затем рядом
// с бинарником, затем в системных каталогах.
// QPA_SSD1680_DEMO_QUIT_MS=<мс> завершает демо само (для автоматических прогонов).
#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QStringList>
#include <QTimer>
#include <QUrl>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    const QString candidates[] = {
#ifdef QPA_SSD1680_QML_DIR
        QStringLiteral(QPA_SSD1680_QML_DIR "/Main.qml"),
#endif
        QCoreApplication::applicationDirPath() + QStringLiteral("/Main.qml"),
        QStringLiteral("/usr/local/share/qpa_ssd1680/Main.qml"),
        QStringLiteral("/usr/share/qpa_ssd1680/Main.qml"),
    };
    QString qmlPath;
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            qmlPath = candidate;
            break;
        }
    }
    if (qmlPath.isEmpty()) {
        qWarning("qml: Main.qml не найден ни в одном из путей поиска");
        return 1;
    }

    engine.load(QUrl::fromLocalFile(qmlPath));
    if (engine.rootObjects().isEmpty()) {
        qWarning("qml: не загрузился %s", qPrintable(qmlPath));
        return 1;
    }

    // для автоматических прогонов: QPA_SSD1680_DEMO_QUIT_MS=<мс> завершает
    // демо штатно, с остановкой вывода кадров и переводом панели в deep sleep
    bool quitOk = false;
    const int quitMs = qEnvironmentVariableIntValue("QPA_SSD1680_DEMO_QUIT_MS", &quitOk);
    if (quitOk && quitMs > 0) {
        QTimer::singleShot(quitMs, &app, &QGuiApplication::quit);
    }
    return app.exec();
}
