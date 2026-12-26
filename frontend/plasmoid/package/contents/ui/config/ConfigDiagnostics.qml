import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.swim233.lyrics

Kirigami.ScrollablePage {
    id: page

    property bool unsavedChanges: backend.dirty
    property bool saveFailed: false
    function saveConfig() { page.saveFailed = !backend.save(); }

    BackendConfig { id: backend }

    ColumnLayout {
        width: parent.width
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: true
            type: Kirigami.MessageType.Information
            text: i18n("These diagnostic settings affect the lyrics service. Restart plasma-lyricsd after saving.")
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: page.saveFailed
            type: Kirigami.MessageType.Error
            text: i18n("Could not save the diagnostic settings.")
        }

        RestartFeedback {
            objectName: "restartFeedback"
            Layout.fillWidth: true
            succeeded: backend.restartState === BackendConfig.RestartSucceeded
            failed: backend.restartState === BackendConfig.RestartFailed
            errorText: backend.restartError
        }

        Kirigami.FormLayout {
            Layout.fillWidth: true

            QQC2.CheckBox {
                Kirigami.FormData.label: i18n("Log file:")
                text: i18n("Also write a log file")
                checked: backend.fileLoggingEnabled
                onToggled: backend.fileLoggingEnabled = checked
            }
            QQC2.TextField {
                Kirigami.FormData.label: i18n("Log file path:")
                visible: backend.fileLoggingEnabled
                text: backend.logFilePath
                onTextEdited: backend.logFilePath = text
            }
            QQC2.CheckBox {
                Kirigami.FormData.label: i18n("Debug details:")
                text: i18n("Record debug details")
                checked: backend.debugLoggingEnabled
                onToggled: backend.debugLoggingEnabled = checked
            }
            QQC2.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 20
                text: i18n("Adds request URLs, match scoring and player events to the log. Takes effect after the service restarts.")
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.disabledTextColor
                font: Kirigami.Theme.smallFont
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            QQC2.Button {
                text: i18n("Reload")
                icon.name: "view-refresh"
                onClicked: {
                    page.saveFailed = false;
                    backend.load();
                }
            }
            QQC2.Button {
                text: i18n("Save")
                icon.name: "document-save"
                enabled: backend.dirty
                onClicked: page.saveConfig()
            }
            QQC2.Button {
                objectName: "restartServiceButton"
                text: i18n("Save and restart service")
                icon.name: "system-reboot"
                enabled: !backend.restartInProgress
                onClicked: {
                    if (backend.dirty) page.saveConfig();
                    if (!page.saveFailed) backend.restartService();
                }
            }
        }
    }
}
