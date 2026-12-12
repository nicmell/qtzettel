#pragma once

#include <QString>
#include <QStringView>

// `text` with each numeric entity and each of &amp; &lt; &gt; &quot; &apos;
// and &nbsp; decoded. Each other entity stays as written.
QString decodeEntities(QStringView text);
