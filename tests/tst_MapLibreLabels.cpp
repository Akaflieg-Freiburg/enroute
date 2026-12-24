/***************************************************************************
 *   Copyright (C) 2026 by Stefan Kebekus                                  *
 *   stefan.kebekus@gmail.com                                              *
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

#include <array>
#include <vector>

#include <QTest>

#include <mbgl/map/transform_state.hpp>
#include <mbgl/renderer/buckets/symbol_bucket.hpp>
#include <mbgl/text/collision_feature.hpp>
#include <mbgl/text/collision_index.hpp>
#include <mbgl/text/glyph.hpp>
#include <mbgl/util/mat4.hpp>

/*
 * Test of a patch that enroute carries for MapLibre Native, see doc/maplibre.md
 *
 * Airspaces are labeled along their boundary, and 'text-offset' moves the label to
 * the inside. Where two airspaces share a boundary, the labels are on opposite sides
 * of the line and both must be shown. Without the patch, MapLibre reserves the space
 * on the line rather than where the text is, so that only one label survives.
 *
 * The test looks at the behaviour only, and not at how the patch achieves it.
 */

namespace {

constexpr int viewportSize = 512;
constexpr float fontSize = 24.0F;
constexpr float halfLabelLength = 50.0F;
constexpr float halfLabelHeight = 12.0F;

// 'text-offset' of the labels, in the unit that MapLibre uses internally (24 = 1em)
constexpr float oneEm = 24.0F;

// A label along a horizontal line through the middle of the viewport
class LineLabel
{
public:
    LineLabel(float offset, bool reversed)
        : line(reversed ? mbgl::GeometryCoordinates {{456, 256}, {56, 256}}
                        : mbgl::GeometryCoordinates {{56, 256}, {456, 256}}),
          symbol({256.0F, 256.0F}, 0, fontSize, fontSize, {{0.0F, offset}},
                 mbgl::WritingModeType::Horizontal, line, {200.0F, 200.0F}),
          feature(line, mbgl::Anchor(256.0F, 256.0F, 0.0F, 0), shaping(), 1.0F, 0.0F,
                  mbgl::style::SymbolPlacementType::Line,
                  mbgl::IndexedSubfeature(0, "layer", "bucket", 0), 1.0F, 0.0F)
    {
        symbol.glyphOffsets = {-halfLabelLength, halfLabelLength};
    }

    // Place the label, and reserve its space if there is room for it
    bool place(mbgl::CollisionIndex& index, const mbgl::TransformState& state) const
    {
        // One tile unit is one pixel. The w component is chosen so that the
        // perspective does not change sizes.
        const auto w = static_cast<double>(state.getCameraToCenterDistance());
        mbgl::mat4 posMatrix;
        mbgl::matrix::identity(posMatrix);
        posMatrix[0] = 2.0*w/viewportSize;
        posMatrix[5] = -2.0*w/viewportSize;
        posMatrix[12] = -w;
        posMatrix[13] = w;
        posMatrix[15] = w;

        mbgl::mat4 labelPlaneMatrix;
        mbgl::matrix::identity(labelPlaneMatrix);

        std::vector<mbgl::ProjectedCollisionBox> boxes;
        const auto placed = index.placeFeature(feature, {0.0F, 0.0F}, posMatrix, labelPlaneMatrix,
                                               1.0F, symbol, 1.0F, fontSize,
                                               false, false, false, std::nullopt, std::nullopt, boxes).first;
        if (placed)
        {
            index.insertFeature(feature, boxes, false, 0, 0);
        }
        return placed;
    }

private:
    static mbgl::Shaping shaping()
    {
        mbgl::Shaping result;
        result.top = -halfLabelHeight;
        result.bottom = halfLabelHeight;
        result.left = -halfLabelLength;
        result.right = halfLabelLength;
        return result;
    }

    mbgl::GeometryCoordinates line;
    mbgl::PlacedSymbol symbol;
    mbgl::CollisionFeature feature;
};

} // namespace


class tst_MapLibreLabels : public QObject
{
    Q_OBJECT

private slots:
    void labelsOnOneLine_data();
    void labelsOnOneLine();
};


void tst_MapLibreLabels::labelsOnOneLine_data()
{
    QTest::addColumn<float>("offset1");
    QTest::addColumn<bool>("reversed1");
    QTest::addColumn<float>("offset2");
    QTest::addColumn<bool>("reversed2");
    QTest::addColumn<bool>("bothShown");

    // Neighbouring airspaces: same style, but the shared line runs the other way
    QTest::newRow("shared boundary, opposite directions") << oneEm << false << oneEm << true << true;
    QTest::newRow("shared boundary, order swapped") << oneEm << true << oneEm << false << true;
    QTest::newRow("same direction, opposite offsets") << oneEm << false << -oneEm << false << true;

    // Labels that are drawn on top of each other must still collide
    QTest::newRow("same side of the line") << oneEm << false << oneEm << false << false;
    QTest::newRow("same side, opposite directions") << oneEm << false << -oneEm << true << false;
    QTest::newRow("no offset") << 0.0F << false << 0.0F << true << false;
}


void tst_MapLibreLabels::labelsOnOneLine()
{
    QFETCH(float, offset1);
    QFETCH(bool, reversed1);
    QFETCH(float, offset2);
    QFETCH(bool, reversed2);
    QFETCH(bool, bothShown);

    mbgl::TransformState state;
    state.setSize({viewportSize, viewportSize});
    mbgl::CollisionIndex index(state, mbgl::MapMode::Continuous);

    QVERIFY(LineLabel(offset1, reversed1).place(index, state));
    QCOMPARE(LineLabel(offset2, reversed2).place(index, state), bothShown);
}

QTEST_APPLESS_MAIN(tst_MapLibreLabels)

#include "tst_MapLibreLabels.moc"
