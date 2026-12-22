// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Done-when check 1 (README): every slice can be hit anywhere in its sector,
// out to the screen edge (rule 1.12), at every zoom (rule 1.15); and the edge
// fan keeps every slice on screen (rule 1.6).

#include "geometry.h"

#include <QTest>
#include <cmath>

using namespace ticktock::pieengine;

namespace
{
const Rect screen{0, 0, 1920, 1080};
const Metrics m;

// The first point on the ray where it leaves the screen.
double distanceToEdge(Point c, double angle)
{
    double lo = 0, hi = 4000;
    for (int i = 0; i < 60; ++i) {
        const double mid = (lo + hi) / 2;
        const Point p = pointAt(c, angle, mid);
        (p.x >= 0 && p.x <= screen.width && p.y >= 0 && p.y <= screen.height ? lo : hi) = mid;
    }
    return lo;
}

void expectSectorsReachEdge(const PieGeometry &g)
{
    for (const SliceGeometry &s : g.slices) {
        const double width = s.to - s.from;
        for (double f : {0.02, 0.5, 0.98}) {
            const double angle = s.from + width * f;
            const double edge = distanceToEdge(g.center, angle);
            for (double d = g.hubRadius + 0.5; d < edge; d += std::max(1.0, edge / 40)) {
                const Hit h = hitTest(g, pointAt(g.center, angle, d));
                QCOMPARE(int(h.kind), int(Hit::Kind::Slice));
                QCOMPARE(h.slice, s.index);
            }
            const Hit atEdge = hitTest(g, pointAt(g.center, angle, edge - 0.01));
            QCOMPARE(atEdge.slice, s.index);
        }
    }
}
} // namespace

class GeometryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void angles()
    {
        const Point c{100, 100};
        QCOMPARE(angleOf(c, {100, 50}), 0.0);
        QCOMPARE(angleOf(c, {150, 100}), 90.0);
        QCOMPARE(angleOf(c, {100, 150}), 180.0);
        QCOMPARE(angleOf(c, {50, 100}), 270.0);
    }

    // Rule 2.32: a hollow ring around content that stays in view. It centers
    // on the content, its rim is a quarter of the radius deep, the opening is
    // the hub (no aim), and sectors still run to the screen edge.
    void hollowRingAroundContent()
    {
        Anchor a;
        a.form = PieForm::Full;
        a.hollow = true;
        a.hubless = false; // the hub's text in the opening (hubless defaults to true, for The Timepiece's fans)
        a.target = {900, 500, 64, 48}; // a file icon
        const PieGeometry g = layoutLevel(8, {}, {0, 0}, screen, 1.0, 0, 0, m, nullptr, &a);
        QCOMPARE(int(g.form), int(PieForm::Full));
        QVERIFY(g.hollow);
        QVERIFY(!g.hubless);
        QCOMPARE(g.center.x, 932.0);
        QCOMPARE(g.center.y, 524.0);
        QCOMPARE(g.radius, m.radius); // no bigger than a regular pie
        QCOMPARE(g.radius - g.innerRadius, m.radius * m.hollowRimDepth);
        QCOMPARE(g.hubRadius, g.innerRadius);
        QCOMPARE(g.homeDotRadius, m.homeDotRadius);
        QCOMPARE(g.slices.size(), 8u);
        QCOMPARE(g.slices[2].center, 90.0);
        // The content's corners are inside the opening: they aim nothing.
        for (const Point p : {Point{900, 500}, Point{964, 500}, Point{900, 548}, Point{964, 548}}) {
            QCOMPARE(int(hitTest(g, p).kind), int(Hit::Kind::Hub));
        }
        // Far out at the top edge still aims the top slice (motion study
        // "A hollow ring: the opening and the edge").
        QCOMPARE(hitTest(g, {932, 1}).slice, 0u);
        expectSectorsReachEdge(g);

        // A 2 x 2 widget (200 px, rule 2.39) needs a wider opening; the plate
        // goes straight below the ring (plate p. 123).
        a.target = {800, 400, 200, 200};
        a.hubless = true;
        const PieGeometry w = layoutLevel(8, {}, {0, 0}, screen, 1.0, 0, 0, m, nullptr, &a);
        QVERIFY(w.hubless);
        QVERIFY(w.innerRadius >= std::hypot(100.0, 100.0));
        QCOMPARE(w.radius - w.innerRadius, m.radius * m.hollowRimDepth);
        const Point plate = platePosition(w, 12);
        QCOMPARE(plate.x, 900.0);
        QCOMPARE(plate.y, 500.0 + w.radius + 12);

        // Zoom scales the ring but the opening still fits the content.
        const PieGeometry z = layoutLevel(8, {}, {0, 0}, screen, 0.5, 0, 0, m, nullptr, &a);
        QVERIFY(z.innerRadius >= std::hypot(100.0, 100.0));

        // At the top edge (decided 2026-12-01) the ring shifts down until it
        // fits, no longer centred on the icon; the same at every edge.
        Anchor top = a;
        top.hubless = false;
        top.target = {900, 4, 64, 48};
        const PieGeometry t = layoutLevel(8, {}, {0, 0}, screen, 1.0, 0, 0, m, nullptr, &top);
        QCOMPARE(t.center.x, 932.0);
        QCOMPARE(t.center.y, screen.y + t.radius + m.rimOverhang); // with what a look draws past the rim (LW-29)
        top.target = {1900, 1060, 16, 16}; // the bottom-right corner
        const PieGeometry br = layoutLevel(8, {}, {0, 0}, screen, 2.0, 0, 0, m, nullptr, &top);
        QCOMPARE(br.center.x, screen.x + screen.width - br.radius - 2 * m.rimOverhang);
        QCOMPARE(br.center.y, screen.y + screen.height - br.radius - 2 * m.rimOverhang);

        // A child ring around it starts at its rim.
        const PieGeometry child = layoutLevel(3, {}, {0, 0}, screen, 1.0, 1, 1, m, &w);
        QCOMPARE(child.innerRadius, w.radius + m.childRingGap); // just outside its rim
        QVERIFY(child.hollow);
        QCOMPARE(child.center.x, w.center.x);
    }

    void fullPieSlotsClockwiseFromTop()
    {
        const PieGeometry g = layoutLevel(8, {}, {960, 540}, screen, 1.0, 0, 0, m);
        QCOMPARE(int(g.form), int(PieForm::Full));
        QCOMPARE(g.slices.size(), 8u);
        for (std::size_t i = 0; i < 8; ++i) {
            QCOMPARE(g.slices[i].center, 45.0 * double(i));
        }
    }

    void hubIsTheOnlyDeadZone()
    {
        const PieGeometry g = layoutLevel(8, {}, {960, 540}, screen, 1.0, 0, 0, m);
        QCOMPARE(int(hitTest(g, {960, 540}).kind), int(Hit::Kind::Hub));
        QCOMPARE(int(hitTest(g, pointAt(g.center, 10, m.hubRadius - 1)).kind), int(Hit::Kind::Hub));
        QCOMPARE(int(hitTest(g, pointAt(g.center, 10, m.hubRadius + 1)).kind), int(Hit::Kind::Slice));
    }

    void sectorsReachTheScreenEdge_data()
    {
        QTest::addColumn<int>("count");
        QTest::addColumn<double>("zoom");
        for (int n : {1, 2, 3, 5, 8}) {
            for (double z : {0.5, 1.0, 2.0, 3.0}) {
                QTest::addRow("%d slices, zoom %.1f", n, z) << n << z;
            }
        }
    }

    void sectorsReachTheScreenEdge()
    {
        QFETCH(int, count);
        QFETCH(double, zoom);
        expectSectorsReachEdge(layoutLevel(std::size_t(count), {}, {960, 540}, screen, zoom, 0, 0, m));
    }

    void zoomChangesOnlySize()
    {
        const PieGeometry a = layoutLevel(8, {}, {960, 540}, screen, 1.0, 0, 0, m);
        const PieGeometry b = layoutLevel(8, {}, {960, 540}, screen, 2.0, 0, 0, m);
        QCOMPARE(b.radius, a.radius * 2);
        for (std::size_t i = 0; i < 8; ++i) {
            QCOMPARE(b.slices[i].center, a.slices[i].center);
        }
    }

    void edgeFans_data()
    {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<int>("form");
        QTest::addColumn<double>("spanStart");
        QTest::newRow("bottom edge") << 960.0 << 1070.0 << int(PieForm::EdgeFan) << 270.0;
        QTest::newRow("top edge") << 960.0 << 5.0 << int(PieForm::EdgeFan) << 90.0;
        QTest::newRow("left edge") << 3.0 << 540.0 << int(PieForm::EdgeFan) << 0.0;
        QTest::newRow("right edge") << 1915.0 << 540.0 << int(PieForm::EdgeFan) << 180.0;
        QTest::newRow("bottom-left corner") << 2.0 << 1078.0 << int(PieForm::CornerFan) << 0.0;
        QTest::newRow("top-right corner") << 1918.0 << 2.0 << int(PieForm::CornerFan) << 180.0;
        QTest::newRow("well inside") << 400.0 << 400.0 << int(PieForm::Full) << 0.0;
    }

    void edgeFans()
    {
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(int, form);
        QFETCH(double, spanStart);
        const PieGeometry g = layoutLevel(8, {}, {x, y}, screen, 1.0, 0, 0, m);
        QCOMPARE(int(g.form), form);
        if (form != int(PieForm::Full)) {
            QCOMPARE(g.spanStart, spanStart);
            // The hub stays whole on screen (a corner fan's apex sits in the
            // corner instead, XC-1: cornerFanSitsFlush()); every slice's
            // direction points into the screen, so its button is never cut off.
            if (g.form != PieForm::CornerFan) {
                QVERIFY(g.center.x >= g.hubRadius && g.center.y >= g.hubRadius);
            }
            for (const SliceGeometry &s : g.slices) {
                const Point tip = pointAt(g.center, s.center, g.radius * 0.6);
                QVERIFY2(tip.x >= 0 && tip.x <= screen.width && tip.y >= 0 && tip.y <= screen.height, QTest::currentDataTag());
            }
            // Order is kept: slice i comes before slice i+1, clockwise.
            for (std::size_t i = 1; i < g.slices.size(); ++i) {
                QVERIFY(g.slices[i].from > g.slices[i - 1].from);
            }
            expectSectorsReachEdge(g);
        }
    }

    void fanDirectionsBehindTheEdgeGoToTheNearerEnd()
    {
        // Bottom-edge fan: straight down from the hub is between the last and
        // the first slice; slightly left of down goes to the first slice.
        const PieGeometry g = layoutLevel(4, {}, {960, 1000}, screen, 1.0, 0, 0, m);
        QCOMPARE(int(g.form), int(PieForm::EdgeFan));
        QCOMPARE(hitTest(g, pointAt(g.center, 200, 70)).slice, 0u);
        QCOMPARE(hitTest(g, pointAt(g.center, 160, 70)).slice, 3u);
    }

    // Rule 2.23, counted as the node-chain plate (p. 19) draws it: the first
    // pie and three levels of submenus are pies (Home, Apps, Files,
    // Documents); below the third submenu level, a list.
    void moreThanEightOrDeeperThanThreeIsAList()
    {
        QCOMPARE(m.maxPieDepth, 4u);
        QCOMPARE(int(layoutLevel(9, {}, {500, 500}, screen, 1.0, 0, 0, m).form), int(PieForm::List));
        QCOMPARE(int(layoutLevel(4, {}, {500, 500}, screen, 1.0, 4, 0, m).form), int(PieForm::List));
        QCOMPARE(int(layoutLevel(4, {}, {500, 500}, screen, 1.0, 3, 0, m).form), int(PieForm::Full));
        const PieGeometry list = layoutLevel(5, {}, {500, 500}, screen, 1.0, 4, 0, m);
        QCOMPARE(hitTest(list, {510, 500 + m.listRowHeight * 2.5}).slice, 2u);
        QCOMPARE(int(hitTest(list, {490, 510}).kind), int(Hit::Kind::None));
    }

    void childRingsShareTheHub()
    {
        const PieGeometry root = layoutLevel(8, {}, {960, 540}, screen, 1.0, 0, 0, m);
        const PieGeometry ring = layoutLevel(6, {}, {0, 0}, screen, 1.0, 1, 1, m, &root);
        QCOMPARE(ring.center.x, root.center.x);
        QCOMPARE(ring.center.y, root.center.y);
        QCOMPARE(ring.innerRadius, root.radius + m.childRingGap);
        QVERIFY(ring.radius > root.radius);
    }

    // Exit check (plan 5.1): a child ring's arc slices also reach the screen
    // edge at every zoom, around any slice of the pie they came from.
    void childArcSectorsReachTheScreenEdge_data()
    {
        QTest::addColumn<double>("zoom");
        QTest::addColumn<int>("from");
        for (double z : {0.5, 1.0, 2.0}) {
            for (int k : {0, 3, 6}) {
                QTest::addRow("zoom %.1f, around slice %d", z, k) << z << k;
            }
        }
    }

    void childArcSectorsReachTheScreenEdge()
    {
        QFETCH(double, zoom);
        QFETCH(int, from);
        const PieGeometry root = layoutLevel(8, {}, {960, 540}, screen, zoom, 0, 0, m);
        PieGeometry ring = layoutLevel(5, {}, {0, 0}, screen, zoom, 1, 1, m, &root);
        shapeAsArc(ring, root.slices[std::size_t(from)].center, root, m);
        QCOMPARE(int(ring.form), int(PieForm::Arc));
        expectSectorsReachEdge(ring);
    }

    // A slice's icon box lies wholly inside its annular sector, in full pies,
    // fans and child-ring arcs, at every zoom (decided 2026-12-04).
    void iconBoxFitsTheSector()
    {
        auto inside = [](const PieGeometry &g, const SliceGeometry &sl, Point p) {
            const double d = std::hypot(p.x - g.center.x, p.y - g.center.y);
            const double a = std::remainder(angleOf(g.center, p) - (sl.from + sl.to) / 2, 360.0);
            return d >= g.innerRadius - 1e-6 && d <= g.radius + 1e-6 && std::fabs(a) <= (sl.to - sl.from) / 2 + 1e-6;
        };
        std::vector<PieGeometry> levels;
        for (double z : {0.5, 1.0, 2.0}) {
            for (int n : {1, 2, 3, 8}) {
                levels.push_back(layoutLevel(std::size_t(n), {}, {960, 540}, screen, z, 0, 0, m));
            }
            levels.push_back(layoutLevel(8, {}, {960, 1075}, screen, z, 0, 0, m)); // edge fan
            levels.push_back(layoutLevel(8, {}, {5, 1075}, screen, z, 0, 0, m)); // corner fan
            const PieGeometry root = levels[levels.size() - 3];
            PieGeometry ring = layoutLevel(6, {}, {0, 0}, screen, z, 1, 1, m, &root);
            shapeAsArc(ring, root.slices[2].center, root, m);
            levels.push_back(ring);
        }
        for (const PieGeometry &g : levels) {
            for (const SliceGeometry &sl : g.slices) {
                const IconBox box = iconBox(g, sl);
                QVERIFY(box.side > 4);
                const double h = box.side / 2;
                for (double dx : {-h, 0.0, h}) {
                    for (double dy : {-h, 0.0, h}) {
                        QVERIFY2(inside(g, sl, {box.center.x + dx, box.center.y + dy}),
                                 qPrintable(QStringLiteral("form %1, slice %2 of %3").arg(int(g.form)).arg(sl.index).arg(g.slices.size())));
                    }
                }
            }
        }
    }

    // A fan placed by its host (pies opened from The Timepiece, rule 4.2):
    // the apex stays exactly where the host put it, even right at the screen
    // edge, in the form and direction the host asked for, with no hub drawn
    // and a dead zone of the host's size; its sectors still reach the edge.
    // A clock-launched fan (the maintainer, 2026-12-04): with the clock's
    // radius passed in px, the slices reach in under the clock with no gap at
    // every pie zoom, the clock's area stays the dead zone, aiming starts at
    // its edge, and icons sit past it.
    void slicesReachUnderTheAnchor_data()
    {
        QTest::addColumn<double>("zoom");
        QTest::addColumn<double>("clock");
        QTest::addColumn<int>("form");
        for (double z : {0.5, 1.0, 2.0}) {
            for (double r : {20.0, 54.0, 90.0, 160.0}) {
                QTest::addRow("zoom %.1f, clock %.0f px, edge fan", z, r) << z << r << int(PieForm::EdgeFan);
                QTest::addRow("zoom %.1f, clock %.0f px, corner fan", z, r) << z << r << int(PieForm::CornerFan);
            }
        }
    }

    void slicesReachUnderTheAnchor()
    {
        QFETCH(double, zoom);
        QFETCH(double, clock);
        QFETCH(int, form);
        const bool corner = form == int(PieForm::CornerFan);
        const Point apex = corner ? Point{1919, 1079} : Point{960, 1079};
        Anchor a;
        a.form = PieForm(form);
        a.spanStart = 270; // up and left from the corner, left-up-right on the edge
        a.deadRadius = 30; // replaced by anchorRadius
        a.anchorRadius = clock;
        PieGeometry g = layoutLevel(8, {}, apex, screen, zoom, 0, 0, m, nullptr, &a);
        QCOMPARE(g.innerRadius, 0.0); // no gap: the fill starts at the apex
        QCOMPARE(g.hubRadius, clock); // the dead zone is the clock, at any zoom
        QCOMPARE(g.anchorRadius, clock);
        QVERIFY(g.radius >= clock + 0.5 * (m.radius - m.hubRadius) * zoom - 1e-9);
        for (const SliceGeometry &sl : g.slices) {
            QCOMPARE(int(hitTest(g, pointAt(apex, sl.center, clock - 0.5)).kind), int(Hit::Kind::Hub));
            const Hit past = hitTest(g, pointAt(apex, sl.center, clock + 0.5));
            QCOMPARE(int(past.kind), int(Hit::Kind::Slice));
            QCOMPARE(past.slice, sl.index);
            const IconBox box = iconBox(g, sl);
            QVERIFY(box.side > 0);
            QVERIFY(box.distance - box.side / std::sqrt(2.0) >= clock - 1e-9); // the icon is past the clock
        }
        expectSectorsReachEdge(g);
        // At the clock's edge instead.
        a.slicesUnderAnchor = false;
        g = layoutLevel(8, {}, apex, screen, zoom, 0, 0, m, nullptr, &a);
        QCOMPARE(g.innerRadius, clock);
        // A child ring around it starts past its rim and keeps the dead zone.
        const PieGeometry ring = layoutLevel(5, {}, {0, 0}, screen, zoom, 1, 1, m, &g);
        QVERIFY(ring.innerRadius > g.radius);
        QCOMPARE(ring.hubRadius, clock);
        // Without anchorRadius, nothing changes.
        a.anchorRadius = -1;
        g = layoutLevel(8, {}, apex, screen, zoom, 0, 0, m, nullptr, &a);
        QCOMPARE(g.innerRadius, 30 * zoom);
        QCOMPARE(g.anchorRadius, 0.0);
    }

    // Audit LW-08: a parent node's name goes below it unless a link of the
    // chain runs there; then to the clearest side.
    void nodeLabelKeepsClearOfTheLinks()
    {
        QCOMPARE(nodeLabelAngle({}), 180.0);
        QCOMPARE(nodeLabelAngle({90}), 180.0); // the next pie to the right: below
        QCOMPARE(nodeLabelAngle({270, 90}), 180.0);
        QCOMPARE(nodeLabelAngle({180}), 0.0); // the next pie below: above
        const double a = nodeLabelAngle({150}); // down and right
        QVERIFY(std::fabs(std::remainder(a - 150, 360.0)) >= 60);
        const double b = nodeLabelAngle({0, 180}); // up and down: a side
        QVERIFY(b == 90 || b == 270);
        for (double l1 = 0; l1 < 360; l1 += 10) {
            for (double l2 = 0; l2 < 360; l2 += 37) {
                const double c = nodeLabelAngle({l1, l2});
                const double clear = std::min(std::fabs(std::remainder(c - l1, 360.0)), std::fabs(std::remainder(c - l2, 360.0)));
                const double gapBetween = std::fabs(std::remainder(l1 - l2, 360.0));
                // Below when that is 60° clear, else at least the larger half-gap less a step.
                QVERIFY2(clear >= std::min(60.0, std::max(gapBetween, 360 - gapBetween) / 2 - 15) - 1e-9, qPrintable(QStringLiteral("%1 %2 -> %3").arg(l1).arg(l2).arg(c)));
            }
        }
    }

    // A pull's notch, 150 px past the rim at zoom 1 (tick-tock-controls, the
    // maintainer, 2026-12-20), is reachable on screen in at least one
    // direction: pies, edge and corner fans and hollow rings, wherever they
    // open, on the smallest, a laptop's, a common and the maintainer's screen.
    // Whole up to zoom 2.5 there; above it tick-tock-controls brings the notch in
    // to the farthest corner of the screen, never nearer than 48 px times the
    // zoom, which has room at every zoom. Since the rotating pull (decision 17 refined, 2026-12-10) the
    // ring turns the pulled slice toward the pointer, so one is enough and
    // nothing is kept free for it.
    void pullNotchReachableInOneDirection()
    {
        const double notch = 150, least = 48; // PullSettings: notchDistance, minNotchDistance
        for (const Rect &on : {Rect{0, 0, 1280, 800}, Rect{0, 0, 1366, 768}, screen, Rect{0, 0, 2752, 1152}}) {
            const auto reachable = [&](const PieGeometry &g, double z) {
                const double out = z <= 2.5 ? notch : least;
                const double farthest = std::hypot(std::max(g.center.x, on.width - g.center.x), std::max(g.center.y, on.height - g.center.y));
                return farthest >= g.radius + out * z - 1e-9;
            };
            for (double z : {0.5, 0.8, 1.0, 1.25, 2.0, 2.5, 3.0}) {
                for (double fx : {0.0, 0.04, 0.1, 0.14, 0.3, 0.5, 0.7, 0.86, 0.9, 0.96, 1.0}) {
                    for (double fy : {0.0, 0.05, 0.1, 0.18, 0.24, 0.5, 0.76, 0.82, 0.9, 0.95, 1.0}) {
                        const Point at{on.width * fx, on.height * fy};
                        const QString where = QStringLiteral("%1x%2, zoom %3 at %4,%5").arg(on.width).arg(on.height).arg(z).arg(at.x).arg(at.y);
                        const PieGeometry g = layoutLevel(5, {}, at, on, z, 0, 0, m); // a pie or a fan
                        QVERIFY2(reachable(g, z), qPrintable(where));
                        for (const double content : {24.0, 96.0, 200.0}) {
                            Anchor a;
                            a.hollow = true;
                            a.hubless = true;
                            a.form = PieForm::Full;
                            a.target = {at.x - content / 2, at.y - content / 2, content, content};
                            QVERIFY2(reachable(layoutLevel(6, {}, at, on, z, 0, 0, m, nullptr, &a), z), qPrintable(where + QStringLiteral(", a ring")));
                        }
                        // Child rings reach further out. From about zoom 1.5 the
                        // second, then the first, is larger than a laptop's
                        // screen: there the notch has to come inward.
                        for (std::size_t ring : {1, 2}) {
                            if (z <= 1.5) {
                                QVERIFY2(reachable(layoutLevel(4, {}, g.center, on, z, ring, ring, m, &g), z), qPrintable(where + QStringLiteral(", a child ring")));
                            }
                        }
                    }
                }
            }
        }
        // 230 px from the bottom: a whole pie.
        QCOMPARE(int(layoutLevel(4, {}, {960, 850}, screen, 1.0, 1, 0, m).form), int(PieForm::Full));
    }

    // A hollow ring moves off its content only as far as its rim and what a
    // look draws past it need (2026-12-16; it kept a pull's room too, and
    // went 250 px off an icon in the desktop's corner). It is whole on screen
    // wherever the screen is large enough for it.
    void hollowRingStaysByItsContent()
    {
        for (const Rect &on : {Rect{0, 0, 1366, 768}, screen, Rect{0, 0, 2752, 1152}}) {
            for (double z : {0.5, 0.8, 1.0, 1.25, 2.0, 3.0}) {
                for (const Point at : {Point{70, 70}, Point{70, on.height / 2}, Point{on.width - 70, on.height - 70}, Point{on.width / 2, on.height / 2}}) {
                    Anchor a;
                    a.hollow = true;
                    a.form = PieForm::Full;
                    a.target = {at.x - 48, at.y - 48, 96, 96};
                    const PieGeometry g = layoutLevel(6, {}, at, on, z, 0, 0, m, nullptr, &a);
                    const QString where = QStringLiteral("%1x%2, zoom %3 at %4,%5").arg(on.width).arg(on.height).arg(z).arg(at.x).arg(at.y);
                    const double reach = g.radius + m.rimOverhang * z;
                    if (2 * reach > on.height) {
                        QVERIFY2(on.height == 768 && z == 3.0, qPrintable(where)); // the only screen too small for it
                        continue;
                    }
                    QVERIFY2(g.center.x - reach >= -1e-9 && g.center.y - reach >= -1e-9 && g.center.x + reach <= on.width + 1e-9
                                 && g.center.y + reach <= on.height + 1e-9,
                             qPrintable(where));
                    QVERIFY2(std::fabs(g.center.x - at.x) <= std::max(0.0, reach - 70) + 1e-9 && std::fabs(g.center.y - at.y) <= std::max(0.0, reach - 70) + 1e-9,
                             qPrintable(where));
                }
            }
        }
    }

    // Audit LW-29 and XC-1: wherever a pie is summoned, at every zoom, its
    // hub stays a margin inside the screen, and a whole pie, a hollow ring
    // or a control keeps its rim and what a look draws past it on screen.
    void placementKeepsHubAndRimOnScreen()
    {
        const double margin = m.hubEdgeMargin;
        for (double z : {0.5, 1.0, 2.0, 3.0}) {
            for (double x : {0.0, 10.0, 30.0, 100.0, 170.0, 960.0, 1750.0, 1890.0, 1920.0}) {
                for (double y : {0.0, 10.0, 30.0, 100.0, 170.0, 540.0, 910.0, 1050.0, 1080.0}) {
                    const PieGeometry g = layoutLevel(8, {}, {x, y}, screen, z, 0, 0, m);
                    const QString at = QStringLiteral("zoom %1 at %2,%3").arg(z).arg(x).arg(y);
                    if (g.form == PieForm::CornerFan) {
                        continue; // its apex sits in the corner (XC-1): cornerFanSitsFlush()
                    }
                    QVERIFY2(g.center.x - g.hubRadius >= margin - 1e-9 && g.center.y - g.hubRadius >= margin - 1e-9, qPrintable(at));
                    QVERIFY2(g.center.x + g.hubRadius <= screen.width - margin + 1e-9 && g.center.y + g.hubRadius <= screen.height - margin + 1e-9, qPrintable(at));
                    if (g.form == PieForm::Full) {
                        const double reach = g.radius + m.rimOverhang * z;
                        QVERIFY2(g.center.x - reach >= -1e-9 && g.center.y - reach >= -1e-9 && g.center.x + reach <= screen.width + 1e-9
                                     && g.center.y + reach <= screen.height + 1e-9,
                                 qPrintable(at));
                    }
                    const PieGeometry c = layoutInPlace(PieForm::Reel, 9, {}, {x, y}, screen, z, m);
                    const double cr = c.radius + m.rimOverhang * z;
                    if (2 * cr <= screen.height) {
                        QVERIFY2(c.center.y - cr >= -1e-9 && c.center.y + cr <= screen.height + 1e-9, qPrintable(at));
                    }
                }
            }
        }
    }

    // XC-1 (the maintainer's decision, 2026-12-08): a corner fan's apex sits
    // in the screen's corner, so both its straight edges are flush with the
    // screen's; the hub stays, cut to the quarter on screen, and the box for
    // its text lies wholly inside that quarter and on screen. All four
    // corners, three zooms.
    void cornerFanSitsFlush()
    {
        const std::vector<std::pair<Point, Point>> corners{{{30, 30}, {0, 0}}, {{1890, 30}, {1920, 0}}, {{1890, 1050}, {1920, 1080}}, {{30, 1050}, {0, 1080}}};
        for (double z : {0.5, 1.0, 2.0}) {
            for (const auto &[at, corner] : corners) {
                const PieGeometry g = layoutLevel(8, {}, at, screen, z, 0, 0, m);
                const QString where = QStringLiteral("zoom %1 at %2,%3").arg(z).arg(at.x).arg(at.y);
                QCOMPARE(int(g.form), int(PieForm::CornerFan));
                QCOMPARE(g.center.x, corner.x);
                QCOMPARE(g.center.y, corner.y);
                // Both straight edges run along the screen's edges, into the screen.
                for (const double edge : {g.spanStart, g.spanStart + g.span}) {
                    const Point p = pointAt(g.center, edge, g.radius);
                    QVERIFY2((std::fabs(p.x - corner.x) < 1e-6 || std::fabs(p.y - corner.y) < 1e-6), qPrintable(where));
                    QVERIFY2(p.x >= -1e-6 && p.x <= screen.width + 1e-6 && p.y >= -1e-6 && p.y <= screen.height + 1e-6, qPrintable(where));
                }
                // The text box: wholly in the hub's quarter on screen.
                const HubTextBox box = hubTextBox(g);
                QVERIFY(box.width > 0.5 * g.hubRadius && box.height > 0);
                for (const double dx : {-box.width / 2, box.width / 2}) {
                    for (const double dy : {-box.height / 2, box.height / 2}) {
                        const Point c{box.center.x + dx, box.center.y + dy};
                        QVERIFY2(c.x >= 0 && c.y >= 0 && c.x <= screen.width && c.y <= screen.height, qPrintable(where));
                        QVERIFY2(distance(c, g.center) < g.hubRadius, qPrintable(where));
                    }
                }
                // Every slice still runs to the screen edge.
                expectSectorsReachEdge(g);
            }
        }
    }

    // Themes' check on XC-1: an edge fan's hub shows only its half on the
    // fan's side; the text box lies wholly in that half, at all four edges
    // (summoned, and anchored with the apex on the edge) and three zooms.
    void edgeFanHubTextStaysInTheVisibleHalf()
    {
        const std::vector<std::pair<Point, double>> edges{{{960, 0}, 90}, {{1920, 540}, 180}, {{960, 1080}, 270}, {{0, 540}, 0}};
        for (double z : {0.5, 1.0, 2.0}) {
            for (const auto &[at, spanStart] : edges) {
                Anchor a;
                a.form = PieForm::EdgeFan;
                a.spanStart = spanStart;
                a.hubless = false;
                for (const bool anchored : {false, true}) {
                    const PieGeometry g = layoutLevel(6, {}, at, screen, z, 0, 0, m, nullptr, anchored ? &a : nullptr);
                    QCOMPARE(int(g.form), int(PieForm::EdgeFan));
                    const HubTextBox box = hubTextBox(g);
                    const QString where = QStringLiteral("zoom %1 at %2,%3%4").arg(z).arg(at.x).arg(at.y).arg(anchored ? QStringLiteral(" anchored") : QString());
                    QVERIFY2(box.width > 0.6 * g.hubRadius, qPrintable(where));
                    const double dir = g.spanStart + g.span / 2;
                    // Room for the name and the second line (2026-12-22),
                    // and no narrower than the one-line box was: about 1.49
                    // hubs in a fan facing up or down, 0.84 facing sideways
                    // (the upright box's width runs along the radius there).
                    QVERIFY2(box.height >= 0.58 * g.hubRadius - 1e-9, qPrintable(where));
                    const bool sideways = std::fabs(std::sin(dir * M_PI / 180)) > 0.5;
                    QVERIFY2(box.width >= (sideways ? 0.84 : 1.49) * g.hubRadius,
                             qPrintable(where + QStringLiteral(" width %1 hubs, span %2 from %3").arg(box.width / g.hubRadius).arg(g.span).arg(g.spanStart)));
                    const Point u{std::sin(dir * M_PI / 180), -std::cos(dir * M_PI / 180)};
                    for (const double dx : {-box.width / 2, box.width / 2}) {
                        for (const double dy : {-box.height / 2, box.height / 2}) {
                            const Point c{box.center.x + dx, box.center.y + dy};
                            QVERIFY2(distance(c, g.center) < g.hubRadius, qPrintable(where)); // inside the hub
                            QVERIFY2((c.x - g.center.x) * u.x + (c.y - g.center.y) * u.y > 0, qPrintable(where)); // on the fan's side
                            QVERIFY2(c.x >= 0 && c.y >= 0 && c.x <= screen.width && c.y <= screen.height, qPrintable(where));
                        }
                    }
                }
            }
        }
    }

    // LW-11 (the Timepiece's live walk): no fan crams slices narrower than
    // Metrics::minSliceArc; a host picks the narrowest form that holds them.
    void fanFormForKeepsSlicesWide()
    {
        QCOMPARE(m.minSliceArc, 30.0);
        for (std::size_t n = 0; n <= 3; ++n) {
            QCOMPARE(int(fanFormFor(n, m)), int(PieForm::CornerFan));
        }
        for (std::size_t n = 4; n <= 6; ++n) {
            QCOMPARE(int(fanFormFor(n, m)), int(PieForm::EdgeFan));
        }
        for (std::size_t n = 7; n <= 8; ++n) {
            QCOMPARE(int(fanFormFor(n, m)), int(PieForm::Full)); // the status fan's 8 never in a quarter
        }
        // Whatever it picks, every slice gets the minimum.
        for (std::size_t n = 1; n <= 8; ++n) {
            const PieForm f = fanFormFor(n, m);
            const double span = f == PieForm::CornerFan ? 90 : f == PieForm::EdgeFan ? 180 : 360;
            QVERIFY(span / double(n) >= m.minSliceArc - 1e-9);
        }
    }

    // LW-69 (the Timepiece's Clock face ring, live screenshot 05d): with the
    // parent off the grid, offsetFromBack() left Detailed 27 degrees wide. For
    // back directions all the way round, odd and even counts: every slice is
    // at least minSliceArc, the slices still tile the ring, the back direction
    // is a boundary or untouched, and the offset slice keeps its larger part.
    void offsetFromBackKeepsSlicesWide()
    {
        for (std::size_t n = 2; n <= m.maxSlices; ++n) {
            const PieGeometry base = layoutLevel(n, {}, {960, 540}, screen, 1.0, 1, 0, m);
            QCOMPARE(int(base.form), int(PieForm::Full));
            for (double back = 0; back < 360; back += 0.25) {
                PieGeometry g = base;
                offsetFromBack(g, back, m);
                const QString where = QStringLiteral("%1 slices, back at %2").arg(n).arg(back);
                double total = 0;
                bool moved = false;
                for (std::size_t i = 0; i < n; ++i) {
                    const SliceGeometry &s = g.slices[i];
                    const SliceGeometry &next = g.slices[(i + 1) % n];
                    const double arc = s.to - s.from;
                    total += arc;
                    QVERIFY2(arc >= m.minSliceArc - 1e-9, qPrintable(where + QStringLiteral(": slice %1 is %2 degrees").arg(i).arg(arc)));
                    QVERIFY2(std::fabs(std::remainder(next.from - s.to, 360.0)) < 1e-9, qPrintable(where + QStringLiteral(": gap after %1").arg(i)));
                    const double inside = std::remainder(s.center - s.from, 360.0);
                    QVERIFY2(inside > 0 && inside < arc, qPrintable(where + QStringLiteral(": slice %1 points outside itself").arg(i)));
                    moved = moved || std::fabs(s.from - base.slices[i].from) > 1e-9 || std::fabs(s.to - base.slices[i].to) > 1e-9;
                }
                QVERIFY2(std::fabs(total - 360) < 1e-6, qPrintable(where));
                if (!moved) {
                    continue;
                }
                bool onBoundary = false;
                for (const SliceGeometry &s : g.slices) {
                    onBoundary = onBoundary || std::fabs(std::remainder(s.from - back, 360.0)) < 1e-9;
                }
                QVERIFY2(onBoundary, qPrintable(where + QStringLiteral(": the back direction is no boundary")));
            }
        }

        // The live case: five slices, the parent at 153 degrees, Detailed's
        // direction 144. Detailed keeps 108 to 153 and the slice after it
        // runs from 153; Classic, before it, is untouched.
        PieGeometry clock = layoutLevel(5, {}, {960, 540}, screen, 1.0, 1, 0, m);
        offsetFromBack(clock, 153, m);
        QCOMPARE(clock.slices[2].from, 108.0);
        QCOMPARE(clock.slices[2].to, 153.0);
        QCOMPARE(clock.slices[3].from, 153.0);
        QCOMPARE(clock.slices[1].to, 108.0);
        QCOMPARE(clock.slices[1].center, 72.0);

        // Eight slices, back on a slice's direction: its larger half is 22.5,
        // so it takes 7.5 more from the far neighbour, which keeps 37.5.
        PieGeometry eight = layoutLevel(8, {}, {960, 540}, screen, 1.0, 1, 0, m);
        offsetFromBack(eight, 90, m);
        QCOMPARE(eight.slices[2].from, 90.0);
        QCOMPARE(eight.slices[2].to, 120.0);
        QCOMPARE(eight.slices[3].from, 120.0);
        QCOMPARE(eight.slices[3].to - eight.slices[3].from, 37.5);
        QCOMPARE(eight.slices[1].to, 90.0);
    }

    void anchoredFans_data()
    {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<int>("form");
        QTest::addColumn<double>("spanStart");
        QTest::newRow("bottom center, half fan") << 960.0 << 1040.0 << int(PieForm::EdgeFan) << 270.0;
        QTest::newRow("top edge, half fan") << 960.0 << 40.0 << int(PieForm::EdgeFan) << 90.0;
        QTest::newRow("right edge, half fan") << 1880.0 << 540.0 << int(PieForm::EdgeFan) << 180.0;
        QTest::newRow("bottom-left corner, quarter fan") << 40.0 << 1040.0 << int(PieForm::CornerFan) << 0.0;
        QTest::newRow("off-center band, half fan") << 1300.0 << 1040.0 << int(PieForm::EdgeFan) << 270.0;
    }
    void anchoredFans()
    {
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(int, form);
        QFETCH(double, spanStart);
        Anchor a;
        a.form = PieForm(form);
        a.spanStart = spanStart;
        a.deadRadius = 30;
        const PieGeometry g = layoutLevel(form == int(PieForm::CornerFan) ? 4 : 8, {}, {x, y}, screen, 1.0, 0, 0, m, nullptr, &a);
        QCOMPARE(int(g.form), form);
        QCOMPARE(g.center.x, x);
        QCOMPARE(g.center.y, y);
        QCOMPARE(g.spanStart, spanStart);
        QCOMPARE(g.span, form == int(PieForm::CornerFan) ? 90.0 : 180.0);
        QVERIFY(g.hubless);
        QCOMPARE(g.hubRadius, 30.0);
        QCOMPARE(g.innerRadius, 30.0);
        QCOMPARE(int(hitTest(g, {x, y - 1}).kind), int(Hit::Kind::Hub));
        QCOMPARE(g.slices.front().from, spanStart);
        expectSectorsReachEdge(g);
        // The plate sits on the center line, past the rim.
        const Point plate = platePosition(g, 10);
        QCOMPARE(qRound(distance(g.center, plate)), qRound(g.radius + 10));
        QCOMPARE(qRound(angleOf(g.center, plate)), qRound(std::fmod(spanStart + g.span / 2, 360.0)));
    }

    void anchoredFanZoomScalesTheDeadZone()
    {
        Anchor a;
        a.deadRadius = 30;
        const PieGeometry g = layoutLevel(8, {}, {960, 1040}, screen, 2.0, 0, 0, m, nullptr, &a);
        QCOMPARE(g.hubRadius, 60.0);
        QCOMPARE(g.radius, m.radius * 2);
        Anchor b; // deadRadius < 0: the hub's size
        QCOMPARE(layoutLevel(8, {}, {960, 1040}, screen, 1.0, 0, 0, m, nullptr, &b).hubRadius, m.hubRadius);
    }

    void childRingsAroundAHublessFanStayHubless()
    {
        Anchor a;
        a.deadRadius = 30;
        const PieGeometry root = layoutLevel(8, {}, {960, 1040}, screen, 1.0, 0, 0, m, nullptr, &a);
        const PieGeometry ring = layoutLevel(5, {}, {0, 0}, screen, 1.0, 1, 1, m, &root);
        QVERIFY(ring.hubless);
        QCOMPARE(ring.hubRadius, 30.0);
        QCOMPARE(ring.spanStart, root.spanStart);
        QCOMPARE(int(ring.form), int(PieForm::EdgeFan));
    }

    void anAnchoredListStaysAList()
    {
        Anchor a;
        QCOMPARE(int(layoutLevel(9, {}, {960, 1040}, screen, 1.0, 0, 0, m, nullptr, &a).form), int(PieForm::List));
    }
};

QTEST_GUILESS_MAIN(GeometryTest)
#include "geometry_test.moc"
