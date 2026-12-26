#ifndef PLUENGINE_IMAGEVIEWNAVIGATION_H
#define PLUENGINE_IMAGEVIEWNAVIGATION_H

#include "PluBase/Types.h"

#include <algorithm>

namespace Plu
{
	// Zoom and pan of an image shown inside a rectangular view. Zoom is view units per image pixel;
	// Pan is the offset of the image center from the view center, in view units.
	struct ImageViewNavigation
	{
		static constexpr float kMinZoom = 0.01f;
		static constexpr float kMaxZoom = 64.0f;

		float Zoom = 1.0f;
		Vec2 Pan = Vec2(0.0f);
		// While set, Update() keeps the whole image visible; any manual zoom or pan clears it.
		bool FollowsFit = true;

		void Fit()
		{
			FollowsFit = true;
		}

		void SetZoom(float zoom)
		{
			FollowsFit = false;
			Zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
			Pan = Vec2(0.0f);
		}

		// Call once per frame, before reading the image rectangle.
		void Update(const Vec2& imageSize, const Vec2& viewSize)
		{
			if (!FollowsFit || imageSize.x <= 0.0f || imageSize.y <= 0.0f) return;
			Zoom = std::clamp(std::min(viewSize.x / imageSize.x, viewSize.y / imageSize.y), kMinZoom, kMaxZoom);
			Pan = Vec2(0.0f);
		}

		// The image point under the cursor stays under it. The cursor is relative to the view center.
		void ZoomAt(const Vec2& cursor, float factor)
		{
			const float newZoom = std::clamp(Zoom * factor, kMinZoom, kMaxZoom);
			Pan = cursor - (cursor - Pan) * (newZoom / Zoom);
			Zoom = newZoom;
			FollowsFit = false;
		}

		void PanBy(const Vec2& delta)
		{
			Pan += delta;
			FollowsFit = false;
		}

		// Top-left corner of the image for a view starting at viewMin.
		Vec2 GetImageMin(const Vec2& viewMin, const Vec2& viewSize, const Vec2& imageSize) const
		{
			return viewMin + viewSize * 0.5f + Pan - imageSize * Zoom * 0.5f;
		}
	};
}

#endif //PLUENGINE_IMAGEVIEWNAVIGATION_H
