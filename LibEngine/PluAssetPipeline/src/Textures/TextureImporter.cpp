//
// Created by Plutex on 2026-02-07.
//

#include "PluEngine/AssetPipeline/Textures/TextureImporter.h"

#include "PluBase/Log.h"
#include "PluEngine/Core/DiskManager.h"
#include "PluEngine/Timer.h"

namespace Plu
{
namespace
{
	constexpr UInt32 kAssetMagic = 0x41554C50; // 'PLUA'
	constexpr UInt32 kImageAssetVersion = 1;
	constexpr const char* kImageAssetTypeName = "ImageInfo";

	// ImageInfo .plubin layout, after the common PLUA header (magic, version, type name, uuid):
	//   UInt32 width, UInt32 height, UInt32 channels, UInt8 grayscale, UInt8 hasAlpha,
	//   width * height * channels bytes of pixels, top row first.
	bool WriteImageAsset(const ImageInfo& image, const PathW& outPath)
	{
		PLU_PROFILE_SCOPE("TextureImport::WriteImageAsset");
		BinaryFileWriter writer(outPath);
		if (!writer.IsOpen()) return false;

		writer.Write(kAssetMagic);
		writer.Write(kImageAssetVersion);
		writer.WriteString(kImageAssetTypeName);

		const UInt64 uuid = PluUUID();
		writer.Write(uuid);

		const UInt32 width = image.GetWidth();
		const UInt32 height = image.GetHeight();
		const UInt32 channels = image.GetChannels();
		const UInt8 grayscale = image.IsGrayscale() ? 1 : 0;
		const UInt8 hasAlpha = image.HasAlpha() ? 1 : 0;
		writer.Write(width);
		writer.Write(height);
		writer.Write(channels);
		writer.Write(grayscale);
		writer.Write(hasAlpha);

		writer.WriteArray(image.GetPixels()->Data(), image.GetMemorySize());
		return writer.CloseFile();
	}
}
}

bool Plu::TextureImport::ImportTexture(const PathW& origin, const PathW &outPath)
{
	PLU_PROFILE_SCOPE("TextureImport::ImportTexture");
	TOwningPointer<ImageInfo> image = ImageInfo::LoadFromFile(origin.ToString().ToNarrow());
	if (!image) {
		PLU_ERROR("Error importing texture {}!", origin.ToString().ToNarrow().CStr());
		return false;
	}
	return WriteImageAsset(*image, outPath);
}

bool Plu::TextureImport::ImportTextureFromMemory(const unsigned char* compressedData, UInt64 size, const PathW& outPath)
{
	PLU_PROFILE_SCOPE("TextureImport::ImportTextureFromMemory");
	TOwningPointer<ImageInfo> image = ImageInfo::LoadFromMemory(compressedData, size);
	if (!image) {
		PLU_ERROR("Error decoding embedded texture from memory!");
		return false;
	}
	return WriteImageAsset(*image, outPath);
}

Plu::TOwningPointer<Plu::ImageInfo> Plu::TextureImport::LoadTexture(const PathW &textPath)
{
	PLU_PROFILE_SCOPE("TextureImport::LoadTexture");
	BinaryFileReader reader(textPath);
	if (!reader.IsOpen()) return {};

	auto fail = [&](const char* reason) -> TOwningPointer<ImageInfo> {
		PLU_ERROR("File {}: {}", String::FromWide(textPath.CStr()).CStr(), reason);
		return {};
	};

	UInt32 magic = 0;
	UInt32 version = 0;
	if (!reader.Read(magic) || !reader.Read(version) || magic != kAssetMagic || version != kImageAssetVersion)
	{
		return fail("invalid magic or version!");
	}

	String typeName;
	if (!reader.ReadString(typeName) || typeName != kImageAssetTypeName)
	{
		return fail("is not an ImageInfo!");
	}

	UInt64 uuid = 0;
	UInt32 width = 0, height = 0, channels = 0;
	UInt8 grayscale = 0, hasAlpha = 0;
	const bool headerRead = reader.Read(uuid)
						 && reader.Read(width)
						 && reader.Read(height)
						 && reader.Read(channels)
						 && reader.Read(grayscale)
						 && reader.Read(hasAlpha);
	if (!headerRead || channels < 1 || channels > 4)
	{
		return fail("has a corrupted image header!");
	}

	UInt64 pixelCount = static_cast<UInt64>(width) * height * channels;
	PLU_INFO("Loading texture: W {}, H {}, C {}, Bytes {}", width, height, channels, pixelCount);
	DynamicArray<UInt8> pixels;
	pixels.Resize(pixelCount);
	if (!reader.ReadArray(pixels.Data(), pixelCount))
	{
		return fail("is truncated!");
	}
	reader.CloseFile();

	TOwningPointer<ImageInfo> image = ImageInfo::FromPixels(width, height, channels,
		ImageContents{ grayscale != 0, hasAlpha != 0 }, std::move(pixels));
	image->Uuid = uuid;
	return image;
}
