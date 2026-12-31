// SPDX-License-Identifier: GPL-3.0-or-later
// Accounts > Sign-in options: your password, your fingerprint, signing in
// without either, and when Raye asks again.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Accounts"), target: "accounts" },
             { text: i18nc("@title settings page", "Sign-in options") }]

    SignInSettings {
        id: signIn
        onPasswordChanged: {
            page.walletError = ""
            page.passwordNotice = hasWallet
                ? i18nc("@info", "Your password has been changed. Type the same new password in the next window, so your saved passwords open when you sign in.")
                : i18nc("@info", "Your password has been changed.")
            page.notice = page.passwordNotice
        }
        onWalletNotAsked: {
            if (page.notice !== "" && page.notice === page.passwordNotice)
                page.notice = i18nc("@info", "Your password has been changed.")
            else
                page.notice = ""
            page.walletError = i18nc("@info", "KDE's wallet service didn't answer. Your saved passwords still have the old password.")
        }
        onNewWalletDone: (keptAs, problem) => {
            page.notice = ""
            page.walletError = problem === "open" ? i18nc("@info", "Your saved passwords are open. Choose \"Set again\" instead, it doesn't ask for the old password.")
                             : problem !== "" ? i18nc("@info", "Your saved passwords could not be put away. Nothing was changed.") : ""
            if (problem === "")
                page.notice = i18nc("@info %1 is a file name", "Sign out, then sign in with your password, to start with no saved passwords. The old ones are kept as \"%1\".", keptAs)
        }
        onPasswordBusyChanged: if (!passwordBusy && passwordError !== "") passwordDialog.open()
    }
    FingerprintSettings {
        id: fingerprint
        onEnrolled: if (!signInEnabled) setSignInEnabled(true)
    }

    AccountUsers { id: users }

    SignInMethods {
        id: methods
        onDone: (op) => page.notice = op === "set-pin" ? i18nc("@info", "Your PIN is ready. Use it on the sign-in and lock screens.")
                                    : op === "clear-pin" ? i18nc("@info", "Your PIN has been removed.")
                                    : i18nc("@info", "Your security questions are saved.")
        onErrorChanged: if (error !== "" && !busy) page.methodError = page.describe(error)
    }
    property string methodError: ""

    function questionsReady() {
        const ids = [row1.questionId, row2.questionId, row3.questionId]
        return new Set(ids).size === 3 && [row1, row2, row3].every(r => r.answer.trim() !== "")
    }

    // one question of the three: which one, and its answer (plain text)
    component QuestionRow: ColumnLayout {
        property int number
        property int firstIndex
        readonly property string questionId: choice.currentValue ?? ""
        readonly property string answer: answerField.text
        function clear() { answerField.clear() }
        Layout.fillWidth: true
        ComboBox {
            id: choice
            objectName: "question" + parent.number
            Layout.fillWidth: true
            textRole: "text"
            valueRole: "id"
            model: methods.catalog
            currentIndex: parent.firstIndex
            Accessible.name: i18nc("@label %1 is 1, 2 or 3", "Question %1", parent.number)
        }
        TextField {
            id: answerField
            objectName: "answer" + parent.number
            Layout.fillWidth: true
            maximumLength: 100
            placeholderText: i18nc("@label", "Your answer")
            Accessible.name: i18nc("@label %1 is 1, 2 or 3", "Answer %1", parent.number)
        }
    }

    // the service's error codes, in words
    function describe(code) {
        switch (code) {
        case "password": return i18nc("@info", "That password isn't right.")
        case "length": return i18nc("@info", "A PIN has 4 to 12 digits.")
        case "digits": return i18nc("@info", "A PIN has digits only.")
        case "simple": return i18nc("@info", "That PIN is too easy to guess. Avoid repeated or consecutive digits.")
        case "mismatch": return i18nc("@info", "The two PINs don't match.")
        case "questions": return i18nc("@info", "Choose three different questions.")
        case "answers": return i18nc("@info", "Answer all three questions.")
        default: return i18nc("@info", "Raye's sign-in service didn't answer. Try again in a moment.")
        }
    }

    property string notice: ""
    property string walletError: ""
    property string passwordNotice: ""

    function fingerList() {
        return fingerprint.fingers.map(f => fingerprint.fingerName(f)).join(", ")
    }

    InfoBar {
        Layout.fillWidth: true
        open: page.notice !== ""
        severity: "success"
        title: page.notice
        onClosed: page.notice = ""
    }

    InfoBar {
        Layout.fillWidth: true
        open: signIn.autoLoginFailed
        severity: "error"
        closable: false
        title: i18nc("@title", "That didn't work")
        message: i18nc("@info", "Automatic sign-in could not be changed.")
    }

    InfoBar {
        objectName: "walletError"
        Layout.fillWidth: true
        open: page.walletError !== ""
        severity: "error"
        title: i18nc("@title", "That didn't work")
        message: page.walletError
        onClosed: page.walletError = ""
    }

    SectionHeader { text: i18nc("@title:group", "Ways to sign in") }

    ButtonCard {
        searchId: "password"
        iconName: "org.raye.settings-sign-in"
        iconFallback: "preferences-desktop-user-password"
        title: i18nc("@title", "Password")
        description: i18nc("@info", "Change the password you sign in with")
        buttonText: i18nc("@action:button", "Change")
        enabled: !signIn.passwordBusy
        onButtonClicked: passwordDialog.open()
    }

    Card {
        searchId: "pin"
        visible: methods.available
        iconName: "org.raye.settings-sign-in"
        iconFallback: "preferences-desktop-user-password"
        title: i18nc("@title", "PIN")
        description: methods.hasPin
                     ? i18nc("@info", "You can sign in and unlock with your PIN or your password.")
                     : i18nc("@info", "Sign in and unlock with a short number. Your password keeps working, and changes to the system (sudo) still ask for it.")
        Row {
            spacing: Theme.s2
            Button {
                text: methods.hasPin ? i18nc("@action:button", "Change") : i18nc("@action:button", "Set up")
                enabled: !methods.busy
                onClicked: pinDialog.open()
            }
            Button {
                visible: methods.hasPin
                text: i18nc("@action:button", "Remove")
                enabled: !methods.busy
                onClicked: removePinDialog.open()
            }
        }
    }

    ButtonCard {
        searchId: "security-questions"
        visible: methods.available
        iconName: "org.raye.settings-sign-in"
        iconFallback: "help-about"
        title: i18nc("@title", "Security questions")
        description: methods.questions.length === 3
                     ? i18nc("@info", "If you forget your PIN or password, answer them on the sign-in or lock screen to set a new one.")
                     : i18nc("@info", "Not set up. Without them, only someone with sudo rights can reset a forgotten password.")
        buttonText: methods.questions.length === 3 ? i18nc("@action:button", "Change") : i18nc("@action:button", "Set up")
        enabled: !methods.busy
        onButtonClicked: questionsDialog.open()
    }

    Card {
        searchId: "fingerprint"
        iconName: "org.raye.settings-fingerprint"
        iconFallback: "preferences-desktop-user-password"
        title: i18nc("@title", "Fingerprint")
        description: !fingerprint.available
                     ? i18nc("@info", "This PC has no fingerprint reader.")
                     : fingerprint.fingers.length === 0
                       ? i18nc("@info", "Sign in with a finger instead of your password")
                       : page.fingerList()
        Row {
            visible: fingerprint.available
            spacing: Theme.s2
            Button {
                text: i18nc("@action:button", "Add a finger")
                onClicked: enrollDialog.open()
            }
            Button {
                visible: fingerprint.fingers.length > 0
                text: i18nc("@action:button", "Remove all")
                onClicked: fingerprint.removeAll()
            }
        }
    }

    Card {
        objectName: "walletCard"
        visible: signIn.hasWallet
        iconName: "org.raye.settings-sign-in"
        iconFallback: "preferences-desktop-user-password"
        title: i18nc("@title", "Saved passwords")
        description: i18nc("@info", "If apps ask for the wallet password after you changed yours, set it again. You may need the old password first.")
        Row {
            spacing: Theme.s2
            Button {
                objectName: "walletAgain"
                text: i18nc("@action:button", "Set again")
                onClicked: {
                    page.walletError = ""
                    signIn.setWalletPassword()
                }
            }
            Button {
                objectName: "walletForgotten"
                text: i18nc("@action:button", "I forgot the old one")
                onClicked: newWalletDialog.open()
            }
        }
    }

    ToggleCard {
        visible: fingerprint.available && fingerprint.fingers.length > 0
        iconName: "org.raye.settings-fingerprint"
        iconFallback: "preferences-desktop-user-password"
        title: i18nc("@title", "Accept my finger when I sign in")
        checked: fingerprint.signInEnabled
        onToggled: fingerprint.setSignInEnabled(checked)
    }

    SectionHeader { text: i18nc("@title:group", "Additional settings") }

    ToggleCard {
        searchId: "automatic-sign-in"
        iconName: "org.raye.settings-sign-in"
        iconFallback: "preferences-desktop-user-password"
        title: i18nc("@title", "Sign in automatically")
        description: signIn.autoLoginUser !== "" && !signIn.autoLogin
                     ? i18nc("@info %1 is a user name", "This PC signs in as %1 by itself. Turning this on makes it you.", signIn.autoLoginUser)
                     : i18nc("@info", "Anyone who turns this PC on gets to your files without a password")
        enabled: !signIn.autoLoginBusy
        checked: signIn.autoLogin
        onToggled: {
            signIn.setAutoLogin(checked)
            checked = Qt.binding(() => signIn.autoLogin)
        }
    }

    ToggleCard {
        searchId: "restart-apps"
        iconName: "org.raye.settings-sign-in"
        iconFallback: "system-reboot"
        title: i18nc("@title", "Automatically save my restartable apps and restart them when I sign back in")
        checked: signIn.restartApps
        onToggled: signIn.restartApps = checked
    }

    ComboCard {
        searchId: "when-away"
        iconName: "org.raye.settings-lock-screen"
        iconFallback: "system-lock-screen"
        title: i18nc("@title", "If you've been away, when should Raye ask you to sign in again?")
        model: [i18nc("@item:inlistbox", "When the screen turns off"), i18nc("@item:inlistbox", "Never")]
        currentIndex: signIn.lockWhenAway ? 0 : 1
        onActivated: (index) => signIn.lockWhenAway = index === 0
    }

    ContentDialog {
        id: passwordDialog
        title: i18nc("@title:window", "Change your password")
        primaryText: i18nc("@action:button", "Change")
        primaryEnabled: currentField.text !== "" && users.passwordProblem(newField.text, confirmField.text) === ""
        onAccepted: signIn.changePassword(currentField.text, newField.text)
        onClosed: {
            currentField.clear()
            newField.clear()
            confirmField.clear()
        }
        Text {
            Layout.fillWidth: true
            visible: signIn.passwordError !== ""
            wrapMode: Text.Wrap
            text: signIn.passwordError
            font: Theme.bodyStrong
            color: Theme.critical
        }
        PasswordField {
            id: currentField
            objectName: "currentPassword"
            Layout.fillWidth: true
            placeholderText: i18nc("@label", "Current password")
        }
        PasswordField {
            id: newField
            objectName: "newPassword"
            Layout.fillWidth: true
            placeholderText: i18nc("@label", "New password")
        }
        PasswordField {
            id: confirmField
            objectName: "confirmPassword"
            Layout.fillWidth: true
            placeholderText: i18nc("@label", "Confirm the new password")
        }
    }

    ContentDialog {
        id: enrollDialog
        title: i18nc("@title:window", "Add a finger")
        primaryText: fingerprint.enrolling ? "" : i18nc("@action:button", "Start")
        closeText: fingerprint.enrolling ? i18nc("@action:button", "Cancel") : i18nc("@action:button", "Close")
        onAccepted: {
            fingerprint.startEnroll(fingerChoice.currentValue)
            enrollDialog.open()
        }
        onRejected: fingerprint.cancelEnroll()
        ComboBox {
            id: fingerChoice
            Layout.fillWidth: true
            visible: !fingerprint.enrolling
            textRole: "text"
            valueRole: "value"
            Accessible.name: i18nc("@title:window", "Add a finger")
            model: ["right-index-finger", "left-index-finger", "right-thumb", "left-thumb", "right-middle-finger",
                    "left-middle-finger", "right-ring-finger", "left-ring-finger", "right-little-finger", "left-little-finger"]
                   .map(f => ({ text: fingerprint.fingerName(f), value: f }))
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: fingerprint.message
            font: Theme.body
            color: Theme.text
        }
        ProgressBar {
            Layout.fillWidth: true
            visible: fingerprint.enrolling && fingerprint.stagesNeeded > 0
            value: fingerprint.stagesNeeded > 0 ? fingerprint.stagesDone / fingerprint.stagesNeeded : 0
        }
    }

    ContentDialog {
        id: pinDialog
        title: methods.hasPin ? i18nc("@title:window", "Change your PIN") : i18nc("@title:window", "Set up a PIN")
        primaryText: i18nc("@action:button", "OK")
        primaryEnabled: !methods.busy && pinPassword.text !== "" && methods.pinProblem(pinField.text, pinConfirm.text) === ""
        onOpened: page.methodError = ""
        onAccepted: methods.setPin(pinPassword.text, pinField.text)
        onClosed: { pinPassword.clear(); pinField.clear(); pinConfirm.clear() }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: i18nc("@info", "4 to 12 digits. Apps that keep passwords in KDE Wallet (Wi-Fi, browsers) ask for your password once after you sign in with a PIN.")
            font: Theme.body
            color: Theme.textSecondary
        }
        Text {
            Layout.fillWidth: true
            visible: page.methodError !== "" || (pinField.text !== "" && methods.pinProblem(pinField.text, pinConfirm.text) !== "" && pinConfirm.text !== "")
            wrapMode: Text.Wrap
            text: page.methodError !== "" ? page.methodError : page.describe(methods.pinProblem(pinField.text, pinConfirm.text))
            font: Theme.bodyStrong
            color: Theme.critical
        }
        PasswordField {
            id: pinPassword
            objectName: "pinPassword"
            Layout.fillWidth: true
            placeholderText: i18nc("@label", "Your password")
        }
        PasswordField {
            id: pinField
            objectName: "newPin"
            Layout.fillWidth: true
            inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhSensitiveData | Qt.ImhHiddenText | Qt.ImhNoPredictiveText
            placeholderText: i18nc("@label", "New PIN")
        }
        PasswordField {
            id: pinConfirm
            objectName: "confirmPin"
            Layout.fillWidth: true
            inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhSensitiveData | Qt.ImhHiddenText | Qt.ImhNoPredictiveText
            placeholderText: i18nc("@label", "Confirm the PIN")
        }
    }

    ContentDialog {
        id: newWalletDialog
        objectName: "newWalletDialog"
        title: i18nc("@title:window", "Start with no saved passwords?")
        primaryText: i18nc("@action:button", "Start new")
        onOpened: page.walletError = ""
        onAccepted: signIn.startNewWallet()
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: i18nc("@info", "Without the old password, nobody can open your saved passwords. Browsers can forget the passwords and sign-ins they keep, and Wi-Fi can ask for its password again.")
                  + "\n\n" + i18nc("@info", "The old ones are not deleted. They stay on this PC under another name, in case you remember the password.")
            font: Theme.body
            color: Theme.textSecondary
        }
    }

    ContentDialog {
        id: removePinDialog
        title: i18nc("@title:window", "Remove your PIN")
        primaryText: i18nc("@action:button", "Remove")
        primaryEnabled: !methods.busy && removePassword.text !== ""
        onOpened: page.methodError = ""
        onAccepted: methods.removePin(removePassword.text)
        onClosed: removePassword.clear()
        Text {
            Layout.fillWidth: true
            visible: page.methodError !== ""
            wrapMode: Text.Wrap
            text: page.methodError
            font: Theme.bodyStrong
            color: Theme.critical
        }
        PasswordField {
            id: removePassword
            objectName: "removePinPassword"
            Layout.fillWidth: true
            placeholderText: i18nc("@label", "Your password")
        }
    }

    ContentDialog {
        id: questionsDialog
        title: i18nc("@title:window", "Security questions")
        primaryText: i18nc("@action:button", "Save")
        primaryEnabled: !methods.busy && questionsPassword.text !== "" && page.questionsReady()
        onOpened: page.methodError = ""
        onAccepted: methods.setQuestions(questionsPassword.text,
                                         [row1.questionId, row2.questionId, row3.questionId],
                                         [row1.answer, row2.answer, row3.answer])
        onClosed: { questionsPassword.clear(); row1.clear(); row2.clear(); row3.clear() }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: i18nc("@info", "Pick three questions only you can answer. Answers ignore capitals, accents and punctuation. They're kept only as a scrambled check, never as text.")
                  + "\n\n" + i18nc("@info", "Anyone who knows these answers can set a new password on this PC, so choose answers others can't find out or guess.")
            font: Theme.body
            color: Theme.textSecondary
        }
        Text {
            Layout.fillWidth: true
            visible: page.methodError !== ""
            wrapMode: Text.Wrap
            text: page.methodError
            font: Theme.bodyStrong
            color: Theme.critical
        }
        QuestionRow { id: row1; number: 1; firstIndex: 0 }
        QuestionRow { id: row2; number: 2; firstIndex: 1 }
        QuestionRow { id: row3; number: 3; firstIndex: 2 }
        PasswordField {
            id: questionsPassword
            objectName: "questionsPassword"
            Layout.fillWidth: true
            placeholderText: i18nc("@label", "Your password")
        }
    }
}
