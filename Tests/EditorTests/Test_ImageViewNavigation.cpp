#include "TestFramework.h"

#include "Utils/ImageViewNavigation.h"

#include <cmath>

using Plu::ImageViewNavigation;

namespace
{
    bool Near(float a, float b) { return std::abs(a - b) < 0.001f; }
}

PLU_TEST(ImageViewNavigation_FitShowsWholeImageCentered)
{
    ImageViewNavigation navigation;
    navigation.Update(Vec2(200.0f, 100.0f), Vec2(100.0f, 100.0f));
    PLU_CHECK(Near(navigation.Zoom, 0.5f));
    const Vec2 min = navigation.GetImageMin(Vec2(10.0f, 20.0f), Vec2(100.0f, 100.0f), Vec2(200.0f, 100.0f));
    PLU_CHECK(Near(min.x, 10.0f));
    PLU_CHECK(Near(min.y, 45.0f));
}

PLU_TEST(ImageViewNavigation_FitFollowsViewSizeUntilManualZoom)
{
    ImageViewNavigation navigation;
    navigation.Update(Vec2(100.0f), Vec2(100.0f));
    navigation.Update(Vec2(100.0f), Vec2(200.0f));
    PLU_CHECK(Near(navigation.Zoom, 2.0f));
    navigation.ZoomAt(Vec2(0.0f), 2.0f);
    navigation.Update(Vec2(100.0f), Vec2(50.0f));
    PLU_CHECK(Near(navigation.Zoom, 4.0f));
}

PLU_TEST(ImageViewNavigation_ZoomKeepsPointUnderCursor)
{
    ImageViewNavigation navigation;
    navigation.SetZoom(1.0f);
    navigation.PanBy(Vec2(7.0f, -3.0f));
    const Vec2 cursor(30.0f, -12.0f);
    const Vec2 before = (cursor - navigation.Pan) / navigation.Zoom;
    navigation.ZoomAt(cursor, 1.7f);
    const Vec2 after = (cursor - navigation.Pan) / navigation.Zoom;
    PLU_CHECK(Near(before.x, after.x));
    PLU_CHECK(Near(before.y, after.y));
}

PLU_TEST(ImageViewNavigation_ZoomAtLimitDoesNotDrift)
{
    ImageViewNavigation navigation;
    navigation.SetZoom(ImageViewNavigation::kMaxZoom);
    navigation.ZoomAt(Vec2(50.0f), 2.0f);
    PLU_CHECK(Near(navigation.Zoom, ImageViewNavigation::kMaxZoom));
    PLU_CHECK(Near(navigation.Pan.x, 0.0f));
}

PLU_TEST(ImageViewNavigation_EmptyImageKeepsZoomFinite)
{
    ImageViewNavigation navigation;
    navigation.Update(Vec2(0.0f), Vec2(100.0f));
    PLU_CHECK(Near(navigation.Zoom, 1.0f));
}
