// SPDX-License-Identifier: GPL-3.0-or-later
// Devices > Printers & scanners. The print service answers through its
// own small programs (lpstat, lpoptions, lp, lpadmin), run in the C locale
// so what they print can be read here. A printer found on the network
// needs no setting up: CUPS lists it and prints to it as it is.
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>

class PrinterList : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // the print service answers
    Q_PROPERTY(bool serviceRunning READ serviceRunning NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    // { name, state ("idle", "printing", "stopped"), isDefault, network }
    Q_PROPERTY(QVariantList printers READ printers NOTIFY changed)
    // printers found on the network or on a USB port that are not set up
    // yet: { name, address, model, usb, suggestedName }
    Q_PROPERTY(QVariantList found READ found NOTIFY foundChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY foundChanged)
    // { device, label }: what SANE sees (a USB scanner, or a network one
    // through sane-airscan)
    Q_PROPERTY(QVariantList scanners READ scanners NOTIFY scannersChanged)
    Q_PROPERTY(bool scannersLoaded READ scannersLoaded NOTIFY scannersChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit PrinterList(QObject *parent = nullptr);
    // for the tests: what starts the service
    PrinterList(const QStringList &serviceHelper, QObject *parent = nullptr);

    bool serviceRunning() const { return m_serviceRunning; }
    bool loaded() const { return m_loaded; }
    QVariantList printers() const { return m_printers; }
    QVariantList found() const { return m_found; }
    bool searching() const { return m_searching; }
    QVariantList scanners() const { return m_scanners; }
    bool scannersLoaded() const { return m_scannersLoaded; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void turnOnService();
    Q_INVOKABLE void setDefault(const QString &name);
    Q_INVOKABLE void printTestPage(const QString &name);
    Q_INVOKABLE void openQueue(const QString &name);
    Q_INVOKABLE void remove(const QString &name);
    // a printer on the network that speaks IPP: "ipp://printer.local/ipp/print"
    Q_INVOKABLE void add(const QString &name, const QString &address);
    Q_INVOKABLE void clearError();
    // look for printers that speak IPP on the network (DNS-SD) and for USB
    // ones that do through ipp-usb; nothing is added
    Q_INVOKABLE void search();
    Q_INVOKABLE void refreshScanners();
    // the Scan app, on this scanner when one is given
    Q_INVOKABLE void openScanApp(const QString &device = QString());

    // ippfind, one "service name|address|model" a line
    static QVariantList parseFound(const QString &output);
    // found printers minus the ones set up, from lpstat -v ("device for
    // NAME: URI"): same host and path, or the dnssd name CUPS keeps
    static QVariantList withoutSetUp(const QVariantList &found, const QString &lpstatV);
    // scanimage -L: "device `airscan:e0:HP' is a eSCL HP Laser MFP scanner"
    static QVariantList parseScanners(const QString &output);

    // lpstat -p: "printer NAME is idle.  enabled since ...",
    // "printer NAME now printing NAME-3.  enabled since ...",
    // "printer NAME disabled since ..."; a map of name to state
    static QVariantMap parseStates(const QString &output);
    // lpstat -e: one name a line, permanent and found ones alike
    static QStringList parseDestinations(const QString &output);
    // lpstat -d: "system default destination: NAME"
    static QString parseDefault(const QString &output);
    Q_INVOKABLE static QString nameProblem(const QString &name);
    Q_INVOKABLE static QString addressProblem(const QString &address);
    // "printer.local" or a pasted URL, as a queue name
    Q_INVOKABLE static QString suggestName(const QString &address);

Q_SIGNALS:
    void changed();
    void testPageSent();
    void foundChanged();
    void scannersChanged();

private:
    using Done = std::function<void(int code, const QString &output)>;
    void run(const QString &program, const QStringList &arguments, Done done);
    void action(const QString &program, const QStringList &arguments, std::function<void()> then = {});

    QStringList m_helper;
    bool m_serviceRunning = false;
    bool m_loaded = false;
    QVariantList m_printers;
    QVariantList m_found;
    bool m_searching = false;
    QVariantList m_scanners;
    bool m_scannersLoaded = false;
    bool m_busy = false;
    QString m_error;
};
