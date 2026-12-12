#include "codefont.h"

#include <QFontDatabase>

QFont codeFont() { return QFontDatabase::systemFont(QFontDatabase::FixedFont); }
