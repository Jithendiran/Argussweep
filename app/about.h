#pragma once
#include "product.h"

#include <KAboutData>

namespace argussweep::app {

// Name, version, licence and authors: for the About popup, the command line and the desktop.
inline KAboutData applicationAboutData()
{
    KAboutData about(QStringLiteral("argussweep"), QString::fromLatin1(product::kDisplayName), QString::fromLatin1(product::kVersion),
                     QString::fromLatin1(product::kSummary), KAboutLicense::GPL_V3);
    about.setLicense(KAboutLicense::GPL_V3, KAboutLicense::OrLaterVersions);
    about.setOrganizationDomain("jithendiran.github.io");
    about.setHomepage(QStringLiteral("https://github.com/Jithendiran/Argussweep"));
    about.addAuthor(QStringLiteral("Jithendiran"));
    about.setBugAddress("https://github.com/Jithendiran/Argussweep/issues");  // else "Report a Bug" leads to KDE
    about.setDesktopFileName(QString::fromLatin1(product::kAppId));
    return about;
}

}  // namespace argussweep::app
