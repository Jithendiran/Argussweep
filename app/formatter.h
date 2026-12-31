// Text for numbers in QML, with the user's units.
#pragma once
#include "settings.h"

#include <QObject>
#include <QStringList>
#include <qqmlintegration.h>

namespace argussweep::app {

class Formatter : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.formatter")
public:
    explicit Formatter(const Settings &settings, QObject *parent = nullptr) : QObject(parent), m_settings(settings) {}
    // A number with its unit, as the user chose it in the settings.
    Q_INVOKABLE [[nodiscard]] QString number(const QString &unit, double value) const { return client::formatNumber(unit, value, m_settings.units()); }
    // The round number for the top of a graph, see client/format.h.
    Q_INVOKABLE [[nodiscard]] double ceiling(const QString &unit, double value) const { return client::niceCeiling(unit, value, m_settings.units()); }
    // A name from outside, for KDE's own dialogs and tooltips, which show text with HTML in it as a small web page. An
    // invisible sign after each "<" keeps it text. Our own labels need none of this: see PlainLabel.
    Q_INVOKABLE [[nodiscard]] static QString plain(QString name) { return name.replace(u'<', QStringLiteral("<\u200B")); }
    // The names of the sizes of one way of writing data, without the automatic entry.
    Q_INVOKABLE [[nodiscard]] QStringList sizeNames(int dataUnit, bool perSecond) const
    {
        QStringList names;
        for (const auto size : {client::Magnitude::Kilo, client::Magnitude::Mega, client::Magnitude::Giga, client::Magnitude::Tera})
            names.append(client::dataSymbol(static_cast<client::DataUnit>(dataUnit), size, perSecond));
        return names;
    }

private:
    const Settings &m_settings;
};

}  // namespace argussweep::app
