#include "glyphs.h"

#include <KIconLoader>
#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace argussweep::app {

void addGlyphs()
{
    KIconLoader *const loader = KIconLoader::global();
    const auto add = [loader] { loader->addAppDir(QCoreApplication::applicationName(), u":/io.github.jithendiran.Argussweep/icons"_s); };
    add();
    // The loader forgets added folders when the user picks another icon theme.
    QObject::connect(loader, &KIconLoader::iconLoaderSettingsChanged, loader, add);
}

QIcon windowIcon()
{
    QIcon own;
    for (const int size : {16, 32, 48, 128})
        own.addFile(u":/io.github.jithendiran.Argussweep/logo/%1.png"_s.arg(size), {size, size});
    return QIcon::fromTheme(u"argussweep"_s, own);
}

}  // namespace argussweep::app
