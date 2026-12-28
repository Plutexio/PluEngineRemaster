//
// Created by Plutex on 2026-02-07.
//

#include "PluEngine/AssetPipeline/Textures/TextureAssetHandler.h"
#include "PluEngine/AssetPipeline/Textures/TextureImporter.h"
#include "PluEngine/PluPaths.h"
#include "PluEngine/AssetCore/AssetDescriptor.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/AssetTypes/StaticMesh/StaticMesh.h"
#include "PluEngine/AssetTypes/Image/ImageInfo.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"

#ifdef PLU_ENGINE_EDITOR_BUILD

Plu::TypeInfo * Plu::TextureAssetHandler::GetAssetTypeViewportClass()
{
	return TypeRegistry::GetInstance()->GetTypeOfName("TextureViewport");
}

DynamicArray<Plu::String> Plu::TextureAssetHandler::GetSupportedImportExtensions()
{
	return {
		// Common
		".png", ".jpg", ".jpeg", ".jpe", ".jfif", ".bmp", ".dib", ".gif", ".tif", ".tiff", ".webp",
		".ico", ".cur", ".svg", ".svgz",
		// Game / graphics
		".tga", ".icb", ".vda", ".vst", ".dds", ".qoi", ".exr", ".hdr", ".tim", ".tm2",
		// Image editors
		".psd", ".psb", ".xcf",
		// Modern codecs
		".avif", ".heic", ".heif", ".jxl", ".jp2", ".j2k", ".j2c", ".jpc", ".jpm",
		// Netpbm
		".pnm", ".ppm", ".pgm", ".pbm", ".pam", ".pfm", ".phm",
		// Film
		".dpx", ".cin",
		// Legacy / workstation
		".pcx", ".dcx", ".sgi", ".ras", ".sun", ".pict", ".pct", ".rla", ".rle", ".pix", ".xbm", ".xpm", ".xwd",
		".wbmp", ".wpg", ".viff", ".mng", ".jng", ".miff", ".ff", ".farbfeld",
		// Camera RAW
		".dng", ".cr2", ".cr3", ".crw", ".nef", ".nrw", ".arw", ".sr2", ".srf", ".srw", ".raf", ".orf", ".rw2",
		".rwl", ".pef", ".3fr", ".fff", ".iiq", ".erf", ".mef", ".mos", ".mrw", ".dcr", ".kdc", ".k25", ".x3f"
	};
}

Plu::TypeInfo * Plu::TextureAssetHandler::GetImportSettingsClass()
{
	return nullptr;
}

void Plu::TextureAssetHandler::HandleAssetImporting(Path &assetPath, Path outPath, void *importSettings,
	TUsePointer<EngineAssetManager> assetManager, TUsePointer<EngineObjectManager> objectManager)
{
	Path outPathForAsset = outPath;
	outPathForAsset += String::Format("/{0}{1}", assetPath.GetStem().CStr(), PLU_BINARY_EXT);
	TextureImport::ImportTexture(assetPath.ToString().ToWide(), outPathForAsset.ToString().ToWide());
	assetManager->LoadAssetDescriptor(outPathForAsset);
}

bool Plu::TextureAssetHandler::IsAssetCreatable()
{
	return false;
}

#endif

Plu::String Plu::TextureAssetHandler::GetSupportedAssetType()
{
	return "ImageInfo";
}

bool Plu::TextureAssetHandler::LoadAssetData(TUsePointer<AssetDescriptor> assetDesc,
	TOwningPointer<IAssetData> *assetDataToPopulate, TUsePointer<EngineAssetManager> assetManager,
	TUsePointer<EngineObjectManager> objectManager, TUsePointer<SceneManager> sceneManager)
{
	TOwningPointer<ImageInfo> image = TextureImport::LoadTexture(assetDesc->AssetPath.ToString().ToWide());
	if (!image) return false;
	*assetDataToPopulate = image;
	return true;
}
