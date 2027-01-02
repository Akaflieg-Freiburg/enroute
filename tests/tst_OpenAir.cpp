/***************************************************************************
 *   Copyright (C) 2027 by Claniel                                         *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************/

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include "fileFormats/OpenAir.h"

using namespace Qt::Literals::StringLiterals;

/* Tests for FileFormats::OpenAir
 *
 * The files that gliding associations publish do not all follow the
 * specification to the letter. The spellings below are taken from such files.
 * The reader refuses a file as a whole if it cannot understand one airspace, so
 * each of them decides whether a file can be imported at all.
 */

namespace {

// The result of reading an OpenAir file with the given content
struct Result
{
    QJsonArray features;
    QStringList errors;
    QStringList warnings;
};

auto read(const QByteArray& content) -> Result
{
    Result result;
    QTemporaryDir const directory;
    auto const fileName = directory.filePath(u"airspace.txt"_s);
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly) || (file.write(content) != content.size()))
    {
        result.errors << u"Cannot write the test file"_s;
        return result;
    }
    file.close();
    result.features = FileFormats::OpenAir::parse(fileName, result.errors, result.warnings).object()[u"features"_s].toArray();
    return result;
}

auto field(const QJsonValue& feature, const QString& name) -> QString
{
    return feature[u"properties"_s][name].toString();
}

// The outline of an airspace
auto outline(const QJsonValue& feature) -> QJsonArray
{
    return feature[u"geometry"_s][u"coordinates"_s][0].toArray();
}

} // namespace


class tst_OpenAir : public QObject
{
    Q_OBJECT

private slots:
    void altitudes_data();
    void altitudes();
    void unclearAltitudes_data();
    void unclearAltitudes();
    void variables();
    void comments();
    void colorBlocks();
};


void tst_OpenAir::altitudes_data()
{
    QTest::addColumn<QByteArray>("altitude");
    QTest::addColumn<QString>("expected");

    for (const auto& [altitude, expected] : std::initializer_list<std::pair<const char*, QString>> {
             {"GND", u"GND"_s},
             {"SFC", u"GND"_s},
             {"FL65", u"FL 65"_s},
             {"2500ft AMSL", u"2500"_s},
             {"1000ft AGL", u"1000 AGL"_s},
             {"UNL", u"FL 660"_s},
             // Other words for unlimited
             {"UNLIM", u"FL 660"_s},
             {"UNLTD", u"FL 660"_s},
             {"Unlimited", u"FL 660"_s},
             // Other words for the reference
             {"1000 GND", u"1000 AGL"_s},
             {"300m GND", u"984 AGL"_s},
             {"500ft SFC", u"500 AGL"_s},
             {"10000ALT", u"10000"_s},
             {"2000 ALT", u"2000"_s},
             // Comment
             {"2500ft AMSL *HX", u"2500"_s}})
    {
        QTest::newRow(altitude) << QByteArray(altitude) << expected;
    }
}


void tst_OpenAir::altitudes()
{
    QFETCH(QByteArray, altitude);
    QFETCH(QString, expected);

    auto const result = read("AC D\nAN TEST\nAL " + altitude + "\nAH " + altitude + "\nV X=48:00:00 N 008:00:00 E\nDC 2\n");
    QCOMPARE(result.errors, QStringList());
    QCOMPARE(result.warnings, QStringList());
    QCOMPARE(result.features.size(), 1);
    QCOMPARE(field(result.features[0], u"BOT"_s), expected);
    QCOMPARE(field(result.features[0], u"TOP"_s), expected);
}


void tst_OpenAir::unclearAltitudes_data()
{
    QTest::addColumn<QByteArray>("altitude");

    for (const auto* altitude : {"NOTAM", "MSL", "UNLUCKY", "1000ft AGL/AMSL", "90 00 MSL", "*2500ft AMSL"})
    {
        QTest::newRow(altitude) << QByteArray(altitude);
    }
}


// The reader must not guess at an altitude.
void tst_OpenAir::unclearAltitudes()
{
    QFETCH(QByteArray, altitude);

    auto const result = read("AC D\nAN TEST\nAL GND\nAH " + altitude + "\nV X=48:00:00 N 008:00:00 E\nDC 2\n");
    QCOMPARE(result.errors.size(), 1);
    QVERIFY(result.features.isEmpty());
}


// Blanks around the equals sign make no difference.
void tst_OpenAir::variables()
{
    auto const arc = [](const QByteArray& x, const QByteArray& d) {
        return read("AC R\nAN TEST\nAL GND\nAH FL65\n" + x + "52:10:47 N 005:13:38 E\n" + d + "-\nDA 5,90,0\n");
    };
    auto const expected = arc("V X=", "V D=");
    auto const withBlanks = arc("V X = ", "V D = ");

    QCOMPARE(expected.errors, QStringList());
    QCOMPARE(withBlanks.errors, QStringList());
    QCOMPARE(withBlanks.warnings, QStringList());
    QVERIFY(outline(expected.features[0]).size() > 9);
    QCOMPARE(outline(withBlanks.features[0]), outline(expected.features[0]));
}


void tst_OpenAir::comments()
{
    auto const circle = [](const QByteArray& name, const QByteArray& radius) {
        return read("AC D\nAN " + name + "\nAL GND\nAH FL65\nV X=48:00:00 N 008:00:00 E\nDC " + radius + "\n");
    };
    auto const expected = circle("TEST", "2");
    auto const withComment = circle("ALBURY 123.25 *TWR HRS-SEE ERSA* NSW", "2 *NM");

    QCOMPARE(withComment.errors, QStringList());
    QCOMPARE(outline(withComment.features[0]), outline(expected.features[0]));

    // An asterisk in a name does not start a comment.
    QCOMPARE(field(withComment.features[0], u"NAM"_s), u"ALBURY 123.25 *TWR HRS-SEE ERSA* NSW"_s);
}


// Blocks that only set colors are not airspaces, and pen and brush are nothing
// to warn about. An airspace without outline is still an error.
void tst_OpenAir::colorBlocks()
{
    QByteArray const colors = "AC Q\nSP 0,2,127,0,127\nSB -1,-1,-1\n\n";
    QByteArray const airspace = "AC D\nAN TEST\nAL GND\nAH FL65\n";
    QByteArray const circle = "V X=48:00:00 N 008:00:00 E\nDC 2\n";

    auto const result = read(colors + colors + airspace + circle + colors);
    QCOMPARE(result.errors, QStringList());
    QCOMPARE(result.warnings, QStringList());
    QCOMPARE(result.features.size(), 1);
    QCOMPARE(field(result.features[0], u"NAM"_s), u"TEST"_s);

    // Pen and brush inside an airspace
    auto const withColors = read("AC D\nSP 0,2,127,0,127\nSB -1,-1,-1\nAN TEST\nAL GND\nAH FL65\n" + circle);
    QCOMPARE(withColors.errors, QStringList());
    QCOMPARE(withColors.warnings, QStringList());
    QCOMPARE(withColors.features.size(), 1);

    QVERIFY(!read(colors + airspace).errors.isEmpty());

    // A block is a color block because it sets colors, not because the reader
    // found nothing in it. DY, a segment of an airway, is not supported.
    QVERIFY(!read("AC R\nDY 48:00:00 N 008:00:00 E\n\n" + airspace + circle).errors.isEmpty());
}


QTEST_GUILESS_MAIN(tst_OpenAir)

#include "tst_OpenAir.moc"
