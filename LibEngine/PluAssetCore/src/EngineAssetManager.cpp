//
// Created by Plutex on 5/20/26.
//

#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/FrameDemand.h"

#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Timer.h"
#include "PluEngine/PluPaths.h"
#include "PluEngine/PluTypes.h"
#include "PluEngine/PluUtils.h"

#include "PluEngine/AssetCore/AssetDescriptor.h"
#include "PluEngine/AssetCore/AssetLoader.h"
#include "PluEngine/Core/DiskManager.h"
#include "PluEngine/Core/Reflection/TypeTraits.h"
#include "PluEngine/ThreadPool/ThreadPool.h"



#ifdef PLU_ENGINE_EDITOR_BUILD
void Plu::EngineAssetManager::DispatchAssetSaveBinary(PluUUID uuid)
{
    CheckOwnerThread();
    TUsePointer<AssetDescriptor> assetDesc = GetAssetDescriptor(uuid);
    if (mAssetLoaders.Contains(assetDesc->AssetType->TypeName)) {
        bool saved = mAssetLoaders[assetDesc->AssetType->TypeName]->DispatchAssetSave(assetDesc,
                mApplicationInfo->AppAssetManager,
                mApplicationInfo->AppObjectManager,
                mApplicationInfo->AppScenesManager
        );
        if (saved) {
            PLU_CORE_TRACE("Asset Saved by Binary! UUID {}", uuid.getUUID());
            return;
        }
    }
    PLU_CORE_WARN("Binary Asset Saving failed: no loader handled UUID {}", uuid.getUUID());
}

void Plu::EngineAssetManager::DispatchAssetSaveJSON(PluUUID uuid)
{
    CheckOwnerThread();
    if (mAssetLoaders.Contains(GetAssetDescriptor(uuid)->AssetType->TypeName)) {
        TUsePointer<AssetDescriptor> assetDesc = GetAssetDescriptor(uuid);
        bool saved = mAssetLoaders[assetDesc->AssetType->TypeName]->DispatchAssetSave(assetDesc,
                mApplicationInfo->AppAssetManager,
               mApplicationInfo->AppObjectManager,
               mApplicationInfo->AppScenesManager
        );
        if (saved) {
            PLU_CORE_TRACE("Asset Saved by JSON! UUID {}", uuid.getUUID());
            return;
        }
    }
    JSON json = TypeSerializer<TypeInfo*>::Serialize(GetAssetDescriptor(uuid)->AssetType, GetAssetData(uuid).GetRaw());
    json["uuid"] = uuid.getUUID();
    DiskManager::SaveJson(GetAssetDescriptor(uuid)->AssetPath.ToString().ToWide(), json);
    PLU_CORE_TRACE("Asset Saved by JSON! UUID {}", uuid.getUUID());
}
#endif

void Plu::EngineAssetManager::LoadJSONAssetData(TUsePointer<AssetDescriptor> assetDesc)
{
    CheckOwnerThread();
    std::optional<nlohmann::json> jsonOpt = DiskManager::LoadJson(assetDesc->AssetPath.ToString().ToWide());
    if (!jsonOpt.has_value()) return;
    const nlohmann::json& json = jsonOpt.value();
    if (!json.contains("typeName")) {
        PLU_CORE_ERROR("Asset at: {} is invalid JSON format", assetDesc->AssetPath.ToString().CStr());
        return;
    }
    String typeName = json["typeName"].get<std::string>().c_str();
    if (mAssetLoaders.Contains(typeName)) {
        mAssetLoaders[typeName]->DispatchAssetLoad(assetDesc, mApplicationInfo->AppAssetManager,
                                                   mApplicationInfo->AppObjectManager,
                                                   mApplicationInfo->AppScenesManager);
        UInt64 uuidToSend = assetDesc->Uuid;
        GetObjectEventDispatcher()->Dispatch("LoadedAssetData", &uuidToSend);
        return;
    }
    TypeInfo* assetType = TypeRegistry::GetInstance()->GetTypeOfName(typeName);
    if (!assetType) return;
    DeserializationContext* dc = new DeserializationContext();
    dc->assetManager = mApplicationInfo->AppAssetManager;
    dc->scenesManager = mApplicationInfo->AppScenesManager;
    void* loadedAsset = assetType->DeSerializeFromJSON(dc, json);
    delete dc;
    dc = nullptr;
    TOwningPointer<IAssetData> loadedAssetInfo = TOwningPointer(static_cast<IAssetData *>(loadedAsset));
    {
        std::unique_lock lock(mMutex);
        mAssetDataMap.Insert(loadedAssetInfo->Uuid, loadedAssetInfo);
    }
    UInt64 uuidToSend = assetDesc->Uuid;
    GetObjectEventDispatcher()->Dispatch("LoadedAssetData", &uuidToSend);
}

void Plu::EngineAssetManager::LoadBinaryAssetData(TUsePointer<AssetDescriptor> assetDesc)
{
    CheckOwnerThread();
    if (mAssetLoaders.Contains(assetDesc->AssetType->TypeName)) {
        mAssetLoaders[assetDesc->AssetType->TypeName]->DispatchAssetLoad(assetDesc, mApplicationInfo->AppAssetManager,
                                                   mApplicationInfo->AppObjectManager,
                                                   mApplicationInfo->AppScenesManager);
        UInt64 uuidToSend = assetDesc->Uuid;
        GetObjectEventDispatcher()->Dispatch("LoadedAssetData", &uuidToSend);
        return;
    }
    PLU_CORE_ERROR("No Loader for asset UUID {} Type {}", assetDesc->Uuid.getUUID(), assetDesc->AssetType->TypeName.CStr());
}

namespace Plu
{
namespace
{
    bool ReadJSONDescriptorHeader(const Path& assetPath, Plu::AssetDescriptorHeader& out)
    {
        std::optional<nlohmann::json> jsonOpt = Plu::DiskManager::LoadJson(assetPath.ToString().ToWide());
        if (!jsonOpt.has_value()) return false;
        const nlohmann::json& json = jsonOpt.value();
        if (!json.contains("typeName") || !json["typeName"].is_string()) {
            PLU_CORE_ERROR("No typeName field in asset at {}!", assetPath.ToString().CStr());
            return false;
        }
        UInt64 uuid = 0;
        if (json.contains("uuid") && json["uuid"].is_number_integer()) {
            uuid = json["uuid"].get<UInt64>();
        }
        if (uuid == 0) {
            PLU_CORE_CRITICAL("No uuid field in asset at {}!", assetPath.ToString().CStr());
            return false;
        }
        out.AssetPath = assetPath;
        out.TypeName = json["typeName"].get<std::string>().c_str();
        out.Uuid = uuid;
        out.LoaderType = Plu::AssetLoaderType::JSON;
#ifdef PLU_ENGINE_EDITOR_BUILD
        if (json.contains("assetName") && json["assetName"].is_string()) {
            out.AssetName = json["assetName"].get<std::string>().c_str();
        } else {
            out.AssetName = assetPath.GetStem();
        }
#endif
        return true;
    }

    bool ReadBinaryDescriptorHeader(const Path& assetPath, Plu::AssetDescriptorHeader& out)
    {
        FILE* file = nullptr;
#ifdef _WIN32
        _wfopen_s(&file, StringW::FromNarrow(assetPath.CStr()).CStr(), L"rb");
#else
        file = fopen(assetPath.CStr(), "rb");
#endif
        if (!file) {
            PLU_CORE_ERROR("Cannot open binary asset {}!", assetPath.CStr());
            return false;
        }

        UInt32 magic = 0;
        UInt32 version = 0;
        bool headerRead = fread(&magic, sizeof(UInt32), 1, file) == 1
                       && fread(&version, sizeof(UInt32), 1, file) == 1;

        constexpr UInt32 kMaxKnownAssetVersion = 3;
        if (!headerRead || magic != 0x41554C50 || version < 1 || version > kMaxKnownAssetVersion) {
            PLU_CORE_ERROR("File {} has invalid magic or version!", assetPath.CStr());
            fclose(file);
            return false;
        }

        // Upper bound only guards against allocating garbage from a corrupted file.
        constexpr UInt32 kMaxTypeNameLength = 1024;
        UInt32 typeLength = 0;
        if (fread(&typeLength, sizeof(UInt32), 1, file) != 1 || typeLength == 0 || typeLength > kMaxTypeNameLength) {
            PLU_CORE_ERROR("File {} has an invalid type name length!", assetPath.CStr());
            fclose(file);
            return false;
        }
        DynamicArray<char> typeBuffer;
        typeBuffer.Resize(typeLength + 1);
        UInt64 uuid = 0;
        bool bodyRead = fread(typeBuffer.Data(), sizeof(char), typeLength, file) == typeLength
                     && fread(&uuid, sizeof(UInt64), 1, file) == 1;
        fclose(file);
        if (!bodyRead) {
            PLU_CORE_ERROR("File {} has a truncated header!", assetPath.CStr());
            return false;
        }
        typeBuffer[typeLength] = '\0';

        out.AssetPath = assetPath;
        out.TypeName = typeBuffer.Data();
        out.Uuid = uuid;
        out.LoaderType = Plu::AssetLoaderType::Binary;
#ifdef PLU_ENGINE_EDITOR_BUILD
        out.AssetName = assetPath.GetStem();
#endif
        return true;
    }

    bool ReadAssetDescriptorHeader(const Path& assetPath, Plu::AssetDescriptorHeader& out)
    {
        try {
#ifdef PLU_ENGINE_EDITOR_BUILD
            if (!assetPath.HasExtension()) return false;
            if (assetPath.GetExtension() == PLU_BINARY_EXT) return ReadBinaryDescriptorHeader(assetPath, out);
            if (assetPath.GetExtension() == PLU_ASSET_EXT || assetPath.GetExtension() == PLU_SCENE_EXT) return ReadJSONDescriptorHeader(assetPath, out);
#else
            if (assetPath.HasExtension()) return false;
            String stem = assetPath.GetStem();
            if (stem.IsEmpty()) return false;
            if (stem[0] == 'j') return ReadJSONDescriptorHeader(assetPath, out);
            if (stem[0] == 'b') return ReadBinaryDescriptorHeader(assetPath, out);
#endif
        } catch (const std::exception& e) {
            PLU_CORE_ERROR("Error reading asset descriptor at {}: {}", assetPath.ToString().CStr(), e.what());
        } catch (...) {
            PLU_CORE_ERROR("Unknown error reading asset descriptor at {}", assetPath.ToString().CStr());
        }
        return false;
    }
}
}

Plu::PluUUID Plu::EngineAssetManager::RegisterAssetDescriptor(const AssetDescriptorHeader& header)
{
    CheckOwnerThread();
    TypeInfo* assetType = TypeRegistry::GetInstance()->GetTypeOfName(header.TypeName);
    if (!assetType) {
        PLU_CORE_ERROR("Error during Asset Descriptor Load! No type with name {}", header.TypeName.CStr());
        return 0;
    }

    TOwningPointer<AssetDescriptor> assetDescriptor = CreateOwning<AssetDescriptor>();
    assetDescriptor->AssetType = assetType;
    assetDescriptor->LoaderType = header.LoaderType;
    assetDescriptor->Uuid = header.Uuid;
    assetDescriptor->AssetPath = header.AssetPath;
#ifdef PLU_ENGINE_EDITOR_BUILD
    assetDescriptor->AssetName = header.AssetName;
#endif
    {
        std::unique_lock lock(mMutex);
        mAssetPathByUUIDMap.Insert(header.AssetPath, header.Uuid);
        mAssetMap.Insert(header.Uuid, assetDescriptor);
        mAssetPathMap.Insert(header.Uuid, header.AssetPath);
    }
    const char* loaderName = header.LoaderType == AssetLoaderType::Binary ? "BINARY" : "JSON";
#ifdef PLU_ENGINE_EDITOR_BUILD
    PLU_CORE_TRACE("New {} asset descriptor loaded! UUID {} Path {}", loaderName, header.Uuid, header.AssetPath.ToString().CStr());
#else
    PLU_CORE_TRACE("New {} asset descriptor loaded! UUID {}", loaderName, header.Uuid);
#endif
    return header.Uuid;
}

void Plu::EngineAssetManager::RegisterAssetDataFromLoader(TOwningPointer<IAssetData> assetData,
    TUsePointer<AssetDescriptor> assetDesc)
{
    CheckOwnerThread();
    {
        std::unique_lock lock(mMutex);
        mAssetDataMap.Insert(assetDesc->Uuid, assetData);
    }
    PLU_CORE_TRACE("Asset Data loaded by loader UUID {}", assetDesc->Uuid.getUUID());
}

static Plu::TUsePointer<Plu::EngineAssetManager> gEngineAssetManager;

Plu::EngineAssetManager::EngineAssetManager()
{
}

Plu::EngineAssetManager::~EngineAssetManager()
{
}

void Plu::EngineAssetManager::Initialize(ApplicationInfo *appInfo)
{
    CheckOwnerThread();
    mApplicationInfo = appInfo;
    gEngineAssetManager = mApplicationInfo->AppObjectManager->GetObjectAsUser<EngineAssetManager>(*GetEngineObjectHandle());
    PrepareLoaders();
}

void Plu::EngineAssetManager::PrepareLoaders()
{
    CheckOwnerThread();
    auto typeMap = TypeRegistry::GetInstance()->GetTypeMap();
    for (auto& entry : *typeMap) {
        if (entry.second->IsDerivedOf(IAssetLoader::GetStaticClass()))
        {
            if (mAssetLoaders.Contains(entry.first)) continue;
            TUsePointer<IAssetLoader> loader = mApplicationInfo->AppObjectManager->CreateObject(entry.second);
            mAssetLoaders.Insert(loader->GetSupportedAssetType(),mApplicationInfo->AppObjectManager->GetObjectAsOwner<IAssetLoader>(*loader->GetEngineObjectHandle()));
        }
    }
}

void Plu::EngineAssetManager::LoadAssetDescriptor(Path assetPath)
{
    AssetDescriptorHeader header;
    if (!ReadAssetDescriptorHeader(assetPath, header)) return;
    // The descriptor's owner has to be main, and "LoadAssetDescriptor" listeners load asset data
    // and create engine objects, so off main only the disk read happens here.
    if (!IsOnMainThread()) {
        mPendingDescriptors.PushBack(std::move(header));
        RequestRedraw();
        return;
    }
    UInt64 uuidToSend = RegisterAssetDescriptor(header);
    if (uuidToSend == 0) return;
    GetObjectEventDispatcher()->Dispatch("LoadAssetDescriptor", &uuidToSend);
}

void Plu::EngineAssetManager::ScanDirectory(const Path &assetPath, bool engineAssets)
{
    CheckOwnerThread();
    PLU_PROFILE_SCOPE("EngineAssetManager::ScanDirectory");
    PLU_CORE_TRACE("Scan directory: {}", assetPath.ToString().CStr());

    DynamicArray<Path> assetPaths;
    {
        PLU_PROFILE_SCOPE("EngineAssetManager::ScanDirectory::Collect");
        for (auto& entry : std::filesystem::recursive_directory_iterator(assetPath.CStr())) {
            if (entry.is_directory()) continue;
            assetPaths.EmplaceBack(entry.path().string().c_str());
        }
    }
    if (assetPaths.IsEmpty()) return;

    DynamicArray<AssetDescriptorHeader> headers;
    headers.Resize(assetPaths.Size());
    {
        PLU_PROFILE_SCOPE("EngineAssetManager::ScanDirectory::ReadHeaders");
        auto readHeader = [&assetPaths, &headers](size_t index) {
            headers[index].Valid = ReadAssetDescriptorHeader(assetPaths[index], headers[index]);
        };
        if (TUsePointer<ThreadPool> threadPool = mApplicationInfo->AppThreadPool) {
            threadPool->ParallelFor(assetPaths.Size(), readHeader);
        } else {
            for (size_t index = 0; index < assetPaths.Size(); ++index) readHeader(index);
        }
    }

    // In directory order, same as the old serial scan, so duplicate UUIDs resolve the same way.
    PLU_PROFILE_SCOPE("EngineAssetManager::ScanDirectory::Register");
    for (const AssetDescriptorHeader& header : headers) {
        if (!header.Valid) continue;
        UInt64 uuidToSend = RegisterAssetDescriptor(header);
        if (uuidToSend == 0) continue;
#ifdef PLU_ENGINE_EDITOR_BUILD
        if (TUsePointer<AssetDescriptor> assetDesc = GetAssetDescriptor(uuidToSend)) {
            assetDesc->IsEngineAsset = engineAssets;
        }
#endif
        GetObjectEventDispatcher()->Dispatch("LoadAssetDescriptor", &uuidToSend);
    }
}

void Plu::EngineAssetManager::LoadAssetData(TUsePointer<AssetDescriptor> assetDesc)
{
    CheckOwnerThread();
    if (!mApplicationInfo) {
        PLU_CORE_ERROR("Asset Manager is not initialized!");
        return;
    }
    if (!assetDesc) {
        PLU_CORE_ERROR("Asset Descriptor is invalid!");
        return;
    }
    PLU_PROFILE_SCOPE("LoadAssetData");
    if (assetDesc->LoaderType == AssetLoaderType::JSON) LoadJSONAssetData(assetDesc);
    if (assetDesc->LoaderType == AssetLoaderType::Binary) LoadBinaryAssetData(assetDesc);
}

Plu::TUsePointer<Plu::AssetDescriptor> Plu::EngineAssetManager::GetAssetDescriptor(PluUUID uuid)
{
    std::shared_lock lock(mMutex);
    const auto data = mAssetMap.Find(uuid);
    if (!data) return nullptr;
    return *data;
}

Plu::TUsePointer<Plu::IAssetData> Plu::EngineAssetManager::GetAssetData(PluUUID uuid)
{
    PLU_PROFILE_SCOPE("GetAssetData");
    // Fast path: already loaded — safe from any thread
    {
        std::shared_lock lock(mMutex);
        auto found = mAssetDataMap.Find(uuid);
        if (found) return *found;
    }
    // Lazy-load: I/O + possible GL setup — main thread only
    PLU_CORE_ASSERT(IsOnMainThread(), "GetAssetData: asset not loaded and called off main thread; use GetAssetDataNoLoad");
    TUsePointer<AssetDescriptor> desc;
    {
        std::shared_lock lock(mMutex);
        auto found = mAssetMap.Find(uuid);
        if (found) desc = *found;
    }
    if (desc) LoadAssetData(desc); // internally takes unique_lock for Insert
    std::shared_lock lock(mMutex);
    auto found = mAssetDataMap.Find(uuid);
    if (!found) return nullptr;
    return *found;
}

Plu::TUsePointer<Plu::IAssetData> Plu::EngineAssetManager::GetAssetData(TUsePointer<AssetDescriptor> assetDesc)
{
    return GetAssetData(assetDesc->Uuid);
}

Plu::TUsePointer<Plu::IAssetData> Plu::EngineAssetManager::GetAssetDataNoLoad(PluUUID uuid) const
{
    std::shared_lock lock(mMutex);
    auto found = mAssetDataMap.Find(uuid);
    // NB: a `found ? *found : nullptr` ternary would force a common type of
    // TOwningPointer<IAssetData>, copy-constructing a temporary owner — which trips
    // PLU_PTR_ASSERT_OWNER off the owning (main) thread. Construct the TUsePointer directly.
    if (!found) return nullptr;
    return *found;
}

void Plu::EngineAssetManager::RequestAssetDataLoad(PluUUID uuid)
{
    // Callable from any thread (typically the render thread on a GetAssetDataNoLoad miss).
    // Cheap fast-out if already loaded so we don't queue work the main thread would no-op.
    if (IsAssetLoaded(uuid)) return;
    // Returns false when the same UUID is already pending — that is the whole dedupe. A new
    // request also asks for frames: Main may be asleep (power saving), and whoever missed the
    // asset needs another frame once it is in.
    if (mPendingLoadRequests.Insert(uuid.getUUID())) RequestRedraw();
}

void Plu::EngineAssetManager::ProcessPendingLoads()
{
    PLU_PROFILE_SCOPE("EngineAssetManager::ProcessPendingLoads");
    PLU_CORE_ASSERT(IsOnMainThread(), "ProcessPendingLoads must run on the main thread");

    // Descriptors first: a data request below may name an asset registered just now.
    if (!mPendingDescriptors.IsEmpty()) {
        Queue<AssetDescriptorHeader> pendingDescriptors;
        mPendingDescriptors.Drain(pendingDescriptors);
        AssetDescriptorHeader header;
        while (pendingDescriptors.TryPopFront(header)) {
            UInt64 uuidToSend = RegisterAssetDescriptor(header);
            if (uuidToSend == 0) continue;
            GetObjectEventDispatcher()->Dispatch("LoadAssetDescriptor", &uuidToSend);
        }
    }

    // Drain and reset in one critical section, so off-main threads can keep posting while we
    // do I/O without a request slipping through the gap between the two.
    DynamicArray<UInt64> pending = mPendingLoadRequests.DrainToArray();
    if (pending.IsEmpty()) return;

    // GetAssetData performs the I/O on the main thread and populates the cache; the render
    // thread will see the data via GetAssetDataNoLoad on a subsequent frame. No lock of ours
    // is held here.
    for (UInt64 uuid : pending) {
        GetAssetData(uuid);
    }
}

Plu::TUsePointer<Plu::IAssetLoader> Plu::EngineAssetManager::GetAssetLoader(TypeInfo *type)
{
    std::shared_lock lock(mMutex);
    if (mAssetLoaders.Contains(type->TypeName)) {
        return mAssetLoaders[type->TypeName];
    }
    return nullptr;
}

bool Plu::EngineAssetManager::AssetExists(PluUUID uuid) const
{
    std::shared_lock lock(mMutex);
    return mAssetMap.Contains(uuid);
}

#ifdef PLU_ENGINE_EDITOR_BUILD
Plu::TUsePointer<Plu::AssetDescriptor> Plu::EngineAssetManager::GetAssetDescriptor(Path assetPath)
{
    std::shared_lock lock(mMutex);
    if (!mAssetPathByUUIDMap.Contains(assetPath)) return nullptr;
    return *mAssetMap.Find(*mAssetPathByUUIDMap.Find(assetPath));
}

Plu::TUsePointer<Plu::IAssetData> Plu::EngineAssetManager::GetAssetData(Path assetPath)
{
    CheckOwnerThread();
    UInt64 uuid;
    TUsePointer<AssetDescriptor> desc;
    {
        std::shared_lock lock(mMutex);
        if (!mAssetPathByUUIDMap.Contains(assetPath)) return nullptr;
        uuid = *mAssetPathByUUIDMap.Find(assetPath);
        auto dataFound = mAssetDataMap.Find(uuid);
        if (dataFound) return *dataFound;
        auto descFound = mAssetMap.Find(uuid);
        if (descFound) desc = *descFound;
    }
    if (desc) LoadAssetData(desc); // internally takes unique_lock for Insert
    std::shared_lock lock(mMutex);
    auto found = mAssetDataMap.Find(uuid);
    if (!found) return nullptr;
    return *found;
}

DynamicArray<Plu::TUsePointer<Plu::IAssetLoader>> Plu::EngineAssetManager::GetAssetLoadersForExtension(String extension)
{
    std::shared_lock lock(mMutex);
    DynamicArray<Plu::TUsePointer<Plu::IAssetLoader>> assetLoaders;
    for (const auto& loader : mAssetLoaders) {
        if (loader.second->GetSupportedImportExtensions().Contains(extension)) assetLoaders.PushBack(loader.second);
    }
    return assetLoaders;
}


#endif

Plu::Path Plu::EngineAssetManager::GetAssetPath(PluUUID uuid)
{
    std::shared_lock lock(mMutex);
    if (!mAssetPathMap.Contains(uuid)) {
        return "";
    }
    return *mAssetPathMap.Find(uuid);
}

Plu::Path Plu::EngineAssetManager::GetAssetPath(TUsePointer<AssetDescriptor> assetDesc)
{
    std::shared_lock lock(mMutex);
    return *mAssetPathMap.Find(assetDesc->Uuid);
}

bool Plu::EngineAssetManager::AssetExistsInPath(Path assetPath) const
{
    std::shared_lock lock(mMutex);
    return mAssetPathByUUIDMap.Contains(assetPath);
}

bool Plu::EngineAssetManager::IsAssetLoaded(PluUUID uuid) const
{
    std::shared_lock lock(mMutex);
    return mAssetDataMap.Contains(uuid);
}

#ifdef PLU_ENGINE_EDITOR_BUILD

bool Plu::EngineAssetManager::AssetExistsWithName(String assetName)
{
    std::shared_lock lock(mMutex);
    for (auto asset : mAssetMap) {
        if (asset.second->AssetName == assetName) return true;
    }
    return false;
}

// True when assetPath points at something inside directory (any depth). Both paths come from
// Path, so their separators are already normalized to the platform's preferred one.
static bool IsPathUnderDirectory(const Plu::Path& assetPath, const Plu::Path& directory)
{
    const Plu::String& dir = directory.ToString();
    const Plu::String& path = assetPath.ToString();
    if (dir.IsEmpty() || path.Length() <= dir.Length()) return false;
    if (!path.StartsWith(dir.CStr())) return false;
    const char separator = path[dir.Length()];
    return separator == '/' || separator == '\\';
}

bool Plu::EngineAssetManager::AnyAssetsUnderDirectory(const Path &directory) const
{
    std::shared_lock lock(mMutex);
    for (const auto& entry : mAssetPathMap) {
        if (IsPathUnderDirectory(entry.second, directory)) return true;
    }
    return false;
}

void Plu::EngineAssetManager::RelocateAssets(const Path &oldPath, const Path &newPath)
{
    CheckOwnerThread();
    if (oldPath == newPath) return;

    std::unique_lock lock(mMutex);

    // Collect first — the second pass rekeys mAssetPathByUUIDMap, which must not happen mid-iteration.
    DynamicArray<UInt64> uuids;
    DynamicArray<Plu::Path> newPaths;
    for (const auto& entry : mAssetPathMap) {
        const Plu::Path& current = entry.second;
        if (current == oldPath) {
            uuids.PushBack(entry.first);
            newPaths.PushBack(newPath);
        } else if (IsPathUnderDirectory(current, oldPath)) {
            // Keep whatever lives below the moved directory, just swap the directory prefix.
            const Plu::String relative = current.ToString().Substring(oldPath.ToString().Length() + 1);
            Plu::Path moved = newPath;
            moved.Append(Plu::Path(relative));
            uuids.PushBack(entry.first);
            newPaths.PushBack(moved);
        }
    }

    for (UInt64 i = 0; i < uuids.Size(); ++i) {
        const Plu::Path* oldAssetPath = mAssetPathMap.Find(uuids[i]);
        if (!oldAssetPath) continue;

        mAssetPathByUUIDMap.Remove(*oldAssetPath);
        mAssetPathByUUIDMap.Insert(newPaths[i], uuids[i]);
        *mAssetPathMap.Find(uuids[i]) = newPaths[i];

        if (TOwningPointer<AssetDescriptor>* assetDesc = mAssetMap.Find(uuids[i])) {
            (*assetDesc)->AssetPath = newPaths[i];
            (*assetDesc)->AssetName = newPaths[i].GetStem();
        }
    }

    PLU_CORE_TRACE("Relocated {} asset(s): {} -> {}", uuids.Size(), oldPath.ToString().CStr(), newPath.ToString().CStr());
}

DynamicArray<Plu::TUsePointer<Plu::AssetDescriptor>> Plu::EngineAssetManager::GetAllAssetDescriptorsOfType(TypeInfo *type)
{
    PLU_PROFILE_SCOPE("EngineAssetManager::GetAllAssetDescriptorsOfType");
    std::shared_lock lock(mMutex);
    DynamicArray<TUsePointer<AssetDescriptor>> assetDescriptors;
    for (auto& entry : mAssetMap) {
        if (entry.second->AssetType->IsDerivedOfOrSame(type)) assetDescriptors.PushBack(entry.second);
    }
    assetDescriptors.Sort([](const TUsePointer<AssetDescriptor>& a, const TUsePointer<AssetDescriptor>& b) {
        const int byName = std::strcmp(a->AssetName.ToLower().CStr(), b->AssetName.ToLower().CStr());
        if (byName != 0) return byName < 0;
        return a->Uuid.getUUID() < b->Uuid.getUUID();
    });
    return assetDescriptors;
}

void Plu::EngineAssetManager::PrepareAssetsForDistribution(Path dir)
{
    CheckOwnerThread();
    Path assetsDir = dir.ToString() + "/ProjectDist";
    std::filesystem::create_directory(assetsDir.CStr());
    for (const auto& asset : mAssetMap) {
        if (asset.second->LoaderType == AssetLoaderType::Undefined) {
            PLU_CORE_ERROR("Cannot prepare asset with Undefined loader type! UUID {}", asset.first);
            continue;
        }
        if (asset.second->LoaderType == AssetLoaderType::Binary) {
            String fileName = asset.second->AssetPath.GetFilename().CStr();
            std::filesystem::copy(asset.second->AssetPath.CStr(), assetsDir.CStr());
            std::filesystem::rename((assetsDir.ToString() + "/" + fileName).CStr(), (assetsDir.ToString() + "/bAsset" + asset.second->Uuid.toString()).CStr());
        } else if (asset.second->LoaderType == AssetLoaderType::JSON) {
            String fileName = asset.second->AssetPath.GetFilename().CStr();
            std::filesystem::copy(asset.second->AssetPath.CStr(), assetsDir.CStr());
            std::filesystem::rename((assetsDir.ToString() + "/" + fileName).CStr(), (assetsDir.ToString() + "/jAsset" + asset.second->Uuid.toString()).CStr());
        }
    }
}

void Plu::EngineAssetManager::ConstructPythonAssetDictionary(Path file)
{
    CheckOwnerThread();
    if (!file.HasFilename()) return;
    if (!file.HasExtension()) return;

    if (file.GetExtension() != ".py") return;

    std::ofstream out(file.CStr(), std::ios::binary);

    auto writeLine = [&out](const String& line) {
        out.write(line.CStr(), static_cast<std::streamsize>(line.Length()));
    };

    // Turn an arbitrary preset/channel/asset name into a valid Python identifier so it can be
    // emitted as a class attribute (e.g. "No Collision!" -> "No_Collision_").
    auto toIdentifier = [](const String& name) -> String {
        String id;
        for (UInt32 i = 0; i < name.Length(); ++i) {
            const char c = name.CStr()[i];
            const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '_';
            id += ok ? c : '_';
        }
        if (id.IsEmpty() || (id.CStr()[0] >= '0' && id.CStr()[0] <= '9'))
            id = "_" + id;
        return id;
    };

    writeLine("class Assets:\n");
    for (const auto& asset : mAssetMap) {
        writeLine("    " + toIdentifier(asset.second->AssetName) + " = " + asset.second->Uuid.toString() + "\n");
    }

    // Collision config (channels + presets) so scripts can reference the project's UE-style
    // collision data by name instead of hard-coding strings. Profile names feed
    // PhysicsBodyComponent.SetCollisionProfile().
    const CollisionConfig& collision = ActiveCollisionConfig();

    writeLine("\nclass CollisionChannels:\n");
    if (collision.ChannelNames.IsEmpty())
        writeLine("    pass\n");
    for (UInt32 i = 0; i < collision.ChannelNames.Size(); ++i)
        writeLine("    " + toIdentifier(collision.ChannelNames[i]) + " = " + String::FromInt(i) + "\n");

    writeLine("\nclass CollisionProfiles:\n");
    if (collision.Profiles.IsEmpty())
        writeLine("    pass\n");
    for (UInt32 i = 0; i < collision.Profiles.Size(); ++i) {
        const String& name = collision.Profiles[i].Name;
        writeLine("    " + toIdentifier(name) + " = \"" + name + "\"\n");
    }

    out.close();
}

void Plu::EngineAssetManager::MarkAssetDirty(TUsePointer<AssetDescriptor> assetDesc)
{
    mDirtyAssets.Insert(assetDesc->Uuid);
}

bool Plu::EngineAssetManager::IsAssetDirty(TUsePointer<AssetDescriptor> assetDesc) const
{
    return mDirtyAssets.Contains(assetDesc->Uuid);
}

bool Plu::EngineAssetManager::AreAnyAssetsDirty() const
{
    return !mDirtyAssets.IsEmpty();
}

void Plu::EngineAssetManager::SaveAsset(TUsePointer<AssetDescriptor> assetDesc)
{
    CheckOwnerThread();
    SaveAsset(assetDesc->Uuid);
}

void Plu::EngineAssetManager::SaveAsset(PluUUID uuid)
{
    CheckOwnerThread();
    if (GetAssetDescriptor(uuid)->LoaderType == AssetLoaderType::Undefined) return;
    if (GetAssetDescriptor(uuid)->IsEngineAsset) {
        PLU_CORE_WARN("Trying to save Engine Asset! Skipping save");
        return;
    }
    mDirtyAssets.Remove(uuid);
    if (GetAssetDescriptor(uuid)->LoaderType == AssetLoaderType::Binary)
    {
        DispatchAssetSaveBinary(uuid);
        return;
    }
    DispatchAssetSaveJSON(uuid);
}

void Plu::EngineAssetManager::SaveAsset(TUsePointer<IAssetData> assetDesc)
{
    CheckOwnerThread();
    SaveAsset(assetDesc->Uuid);
}
#endif

Plu::TUsePointer<Plu::IAssetData> Plu::GetAssetByUUID(UInt64 uuid)
{
    return gEngineAssetManager->GetAssetData(uuid);
}

Plu::TUsePointer<Plu::IAssetData> Plu::GetAssetUserAsRaw(IAssetData *assetInfo)
{
    return gEngineAssetManager->GetAssetData(assetInfo->Uuid);
}

