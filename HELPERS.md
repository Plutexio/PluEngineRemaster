# HELPERS.md

Spis funkcji i makr pomocniczych (helperów) dostępnych w silniku. Zanim napiszesz
własny util, sprawdź czy nie ma już gotowego tutaj.

> **WAŻNE:** Ten plik trzeba aktualizować za każdym razem, gdy dodajesz, usuwasz
> lub zmieniasz funkcję/makro pomocnicze. Patrz sekcja [Utrzymanie](#utrzymanie).

---

## Math / Transform — `PluEngine/PluUtils.h` (`namespace Plu`)

Wszystkie rotacje przyjmowane są w **stopniach** jako `Vec3` (pitch=X, yaw=Y, roll=Z),
wewnętrznie konwertowane na radiany.

| Funkcja | Opis |
|---|---|
| `Vec3 GetForwardVector(Vec3 rot)` | Znormalizowany wektor "do przodu" (`0,0,-1`) dla danej rotacji. |
| `Vec3 GetRightVector(Vec3 rot)` | Znormalizowany wektor "w prawo" (`1,0,0`). |
| `Vec3 GetUpVector(Vec3 rot)` | Znormalizowany wektor "w górę" (`0,1,0`). |
| `double ClampD(double v, double min, double max)` | Clamp dla `double` (reflektowane, `PLU_FUNCTION`). |
| `float ClampF(float v, float min, float max)` | Clamp dla `float`. |
| `int ClampI(int v, int min, int max)` | Clamp dla `int`. |
| `float ClampAngle(float angle, float min, float max)` | Normalizuje kąt do `(-180,180]`, potem clampuje. |
| `float NormalizeAxisDegrees(float angle)` | Wraps an angle in degrees into `(-180,180]` — the form in which a difference between two angles is the shortest way around. |
| `double LerpD(double v, double target, double alpha)` | Interpolacja liniowa dla `double` (reflektowane, `PLU_FUNCTION`). `alpha` **nie** jest clampowana — poza `[0,1]` ekstrapoluje. |
| `float LerpF(float v, float target, float alpha)` | Lerp dla `float`. |
| `int LerpI(int v, int target, float alpha)` | Lerp dla `int` — wynik zaokrąglany do najbliższej liczby całkowitej. |
| `Vec3 LerpVec3(Vec3 v, Vec3 target, float alpha)` | Lerp po składowych dla `Vec3`. |
| `LerpClampedD/F/I/Vec3(v, target, alpha)` | To samo co `Lerp*`, ale `alpha` jest najpierw clampowana do `[0,1]` — wynik nigdy nie wychodzi poza zakres `v..target`. |
| `Vec3 GetLookAtRotatorDegrees(const Vec3& eye, const Vec3& target)` | Rotator (w stopniach) patrzący z `eye` na `target`. |
| `Vec3 GetRotatedPointWithRadius(const Vec3& center, float radius, float angleDeg, const Vec3& axis)` | Punkt na okręgu o promieniu `radius` wokół `center`, obrócony o `angleDeg` wokół `axis`. |
| `Vec3 GetSphericalOrbitPoint(const Vec3& center, float radius, float yawDeg, float pitchDeg)` | Punkt na sferze orbitalnej (yaw/pitch) — przydatne dla kamer orbitalnych. |
| `void NormalizeVec3Rotation(Vec3* vec)` | Normalizuje każdą oś rotacji do zakresu `[0,360)`. |
| `Vec3 GetLocationFromMatrix(const Matrix4& m)` | Translacja z macierzy transformacji (kolumna `m[3]`). |
| `Vec3 GetScaleFromMatrix(const Matrix4& m)` | Skala z macierzy (długości wektorów bazowych `m[0..2]`). |
| `Vec3 GetRotationFromMatrix(const Matrix4& m)` | Rotacja (Euler w **stopniach**, pitch=X/yaw=Y/roll=Z) z macierzy — baza znormalizowana skalą, `quat_cast` → `eulerAngles`. |
| `Quaternion GetQuaternionFromEuler(Vec3 angles)` | Euler angles in **degrees** → quaternion (`glm::quat(glm::radians(angles))`). |
| `Vec4 PackUInt32ToColor(UInt32 id)` | Pakuje 32-bit id (np. obcięty UUID / indeks obiektu) do koloru RGBA `[0,1]` — bajt na kanał (R=bity 0-7 … A=bity 24-31). Do picking framebuffera. `inline`. |
| `UInt32 UnpackColorToUInt32(const Vec4& color)` | Odwrotność `PackUInt32ToColor` — odczytuje id z koloru (z zaokrągleniem, round-trip dokładny dla RGBA8). `inline`. |

`GetForwardVector`, `GetRightVector`, `GetUpVector` oraz funkcje `Clamp*`, `Lerp*`, `LerpClamped*`,
`InterpTo*` i `InterpConstantTo*` są oznaczone `PLU_FUNCTION()` — są reflektowane i dostępne także
z Pythona. Wyjątkiem jest `InterpToQuat`, które `PLU_FUNCTION()` nie ma — nothing blocks it now that
`Quaternion` is a Python type (see "Python math bindings"), so mark it if a script ever needs it.

### Interpolation towards a target — `PluUtils.h` (Unreal-style `*InterpTo`)

Frame-driven counterpart to `Lerp*`: instead of an alpha you pass the frame delta and a speed,
and the function works out the step itself. Call it every tick, feeding the result back into the
same variable:

```cpp
// Camera smoothly catching up to the target position, and a turret slewing at 90°/s.
Location = Plu::InterpToVec3(Location, TargetLocation, deltaTime, 5.0f);
Rotation = Plu::InterpConstantToRotator(Rotation, TargetRotation, deltaTime, 90.0f);
```

| Function | Description |
|---|---|
| `InterpToD/F(val, target, deltaTime, interpSpeed)` | Eases towards `target` by `clamp(deltaTime * interpSpeed, 0, 1)` of the remaining distance — fast at first, slowing down near the target, never overshooting. |
| `Vec3 InterpToVec3(Vec3 val, Vec3 target, float deltaTime, float interpSpeed)` | Same easing on a whole vector (all components share one alpha, so the path is a straight line). |
| `Vec3 InterpToRotator(Vec3 val, Vec3 target, float deltaTime, float interpSpeed)` | Rotations as Euler **degrees** (pitch=X, yaw=Y, roll=Z). Each axis takes the shortest way around (350° → 10° passes through 0); result normalized to `(-180,180]`. |
| `Quaternion InterpToQuat(const Quaternion& val, const Quaternion& target, float deltaTime, float interpSpeed)` | Same easing as a shortest-arc slerp. Preferred wherever rotations are already quaternions (animation pipeline) — no gimbal/wrap-around caveats. Not reflected. |
| `InterpConstantToD/F(val, target, deltaTime, interpSpeed)` | Constant rate: the step is exactly `interpSpeed * deltaTime` (units/second), no ease-out, and the value lands exactly on `target` instead of creeping. |
| `Vec3 InterpConstantToVec3(...)` | Constant rate along the direction to the target — `interpSpeed` is the speed of the whole vector, in units (metres) per second. |
| `Vec3 InterpConstantToRotator(...)` | Constant rate per axis in **degrees/second**, shortest way around, result normalized to `(-180,180]`. Each axis gets the full rate independently (Unreal behaviour). |

`interpSpeed` means something different in the two families: for `InterpTo*` it is "how
aggressively to chase" (1/s — the value covers ~63% of the distance in `1/interpSpeed` seconds),
for `InterpConstantTo*` it is a real velocity. `InterpTo*` with `interpSpeed <= 0` snaps straight
to the target (Unreal convention: no speed = no smoothing), while `InterpConstantTo*` with a
non-positive step simply does not move.

`InterpTo*` is **frame-rate dependent by design** (matching Unreal): a longer frame moves further,
and once `deltaTime * interpSpeed >= 1` it degenerates into a snap. Fine for camera/aim smoothing;
if you need frame-rate independent damping, do not build it out of these.

**Transform komponentu** (`GameObject/WorldComponent.h`, metody `WorldComponent`):

| Funkcja | Opis |
|---|---|
| `Matrix4 WorldComponent::GetWorldMatrix()` | Transform w przestrzeni świata (`parent * local`), cache'owany do najbliższej zmiany transformu. |
| `const Matrix4& WorldComponent::GetWorldMatrixRef()` | The same matrix without the 64-byte copy. Per-frame readers (`RenderSnapshotBuilder` walks every component of the scene) use this one; `GetWorldMatrix()` is a copy of it. |
| `Matrix4 WorldComponent::GetNormalMatrix()` / `const Matrix4& WorldComponent::GetNormalMatrixRef()` | `inverse-transpose` of the world matrix, cached alongside it. Only the upper-left 3x3 is meaningful (and that is all any shader reads — every one of them does `mat3(normalMatrix)`): it is built from a **3x3** inverse, not a 4x4 one. |
| `Vec3 WorldComponent::GetWorldScale()` | Column lengths of the world matrix, computed by the same lazy refresh — a plain read, not a re-derivation. |
| `Vec3 WorldComponent::GetWorldForwardVector()` / `GetWorldRightVector()` / `GetWorldUpVector()` | Unit world-space axes (−Z / +X / +Y) read from the world matrix, so they include every parent's rotation — e.g. the pitched aim of a `CharacterPuppet` camera, which `GameObject::GetObjectForwardVector()` (yaw only) does not see. Same convention as `GetForwardVector(rot)`. Python too. |
| `UInt32 WorldComponent::GetTransformVersion()` | Bumped on every invalidation of the world matrix (own transform, an ancestor's, a reparent). Key for caches of world-space data derived from the transform — compare the stored version instead of re-deriving or comparing matrices. `0` is never a live version, so it is free as a "never computed" marker. Users: `StaticMeshComponent::GetWorldBoundingSphere`, `InstancedStaticMeshComponent`'s instance matrix cache. |
| `Matrix4 WorldComponent::GetMatrixRelativeToGameObject()` | Transform w przestrzeni **obiektu** — cały łańcuch relative transformów w górę, bez macierzy samego `GameObject`. Nie cache'owany. Tego (a nie `GetRelativeLocation/Rotation/Scale`) używa się, gdy komponent może być podpięty przez `AttachTo` pod inny komponent — patrz budowa compound shape'a w `PhysicsWorld::RebuildObjectCollision`. |

**Component attachments** (`GameObject/WorldComponent.h`, methods on `WorldComponent`):

| Function | Description |
|---|---|
| `void AttachTo(WorldComponent* attachPoint, EAttachmentRule rule = KeepRelative)` | Attaches this component under `attachPoint` (both must belong to the same `GameObject`); `nullptr` puts it back directly under the object. Rejects self-attachment and descendant attachment (cycle) with an error log. Moves the owning pointer between attachment lists, invalidates the world matrix of the whole subtree. Does not rebuild the owner's physics body (only the `Relative*Changed` events of `SetRelativeLocation/Rotation/Scale` do). |
| `void Detach(EAttachmentRule rule = KeepRelative)` | `AttachTo(nullptr, rule)`. |
| `void SnapToAttachParent(bool keepScale = false)` | Clears the relative transform, so the component sits on its attach point — or on the owning object's origin when it has none (hence no „is attached" guard, unlike the `GameObject` version). In the editor: right-click a row in the Inspector's component tree. |
| `bool IsAttachedTo(WorldComponent* component)` | True when `component` is this component's parent, grandparent, … Used by the cycle guard and by the editor's drag&drop target test. |
| `TUsePointer<WorldComponent> GetParentComponent()` | Attach point, or null when the component hangs directly off the `GameObject`. |
| `DynamicArray<TUsePointer<WorldComponent>> GetChildren()` | Components attached directly under this one (one level). |

`EAttachmentRule::KeepRelative` leaves the relative transform alone (component snaps into the new parent's space); `KeepWorld` recomputes it so the component stays put in the world — that is what the editor's Inspector drag&drop uses; `SnapToTarget` zeroes it (sits exactly on the parent/socket). Whole-object views (physics, ticking, `GetComponentByClass`) go through `GameObject::GetObjectWorldComponents()`, which flattens the attachment tree; `GetDirectlyAttachedWorldComponents()` returns only the roots (serialization writes children nested under them). `GameObject::GetAllComponentsByClass(componentClass)` returns every component derived from the class (world components from the flattened tree, otherwise the plain component list) — the multi-result counterpart of `GetComponentByClass`. `GameObject::GetComponentByUUID(uuid)` / `GetWorldComponentByUUID(uuid)` find a component by its `Uuid` — the first in the plain component list only, the second in the flattened world component tree; both take `UInt64` (so Python can call them; `PluUUID` converts implicitly) and return null for no match or UUID 0.

`EngineObjectHandle` (`Core/Objects/EngineObjectHandle.h`) has `ToString()` and a `DefaultHash` specialization, so it can key a `HashMap` directly (per-scene maps: physics worlds, render-thread particle spawners).

**Object attachments** (`GameObject/GameObject.h`, methods on `GameObject`) — UE's `AActor::AttachToComponent`:

| Function | Description |
|---|---|
| `void AttachToComponent(WorldComponent* parent, const String& socket = "", EAttachmentRule rule = KeepRelative)` | Object rides another object's component, optionally a named socket (skeletal mesh attach point). Rejects a null parent, its own components and cycles with an error log. |
| `void AttachToObject(GameObject* parent, EAttachmentRule rule = KeepRelative)` | Object rides another object's transform. PluEngine has no root component like `AActor`, so this is the plain object-to-object parenting the outliner uses. |
| `void DetachFromParent(EAttachmentRule rule = KeepWorld)` | Releases the attachment. |
| `void SnapToAttachParent(bool keepScale = false)` | Clears the relative transform (location/rotation zeroed, scale 1), so the object sits exactly on its attach point — same end state as attaching with `SnapToTarget`. `keepScale` resets placement only. No-op when unattached. In the editor: „Snap to parent" / „Snap (keep scale)" in the Inspector's Attachment section and in the Structure panel's context menu. |
| `bool IsAttached()` / `TUsePointer<WorldComponent> GetAttachParentComponent()` / `TUsePointer<GameObject> GetAttachParentObject()` / `const String& GetAttachSocketName()` | Current attachment. `GetAttachParentObject` answers for both link kinds (component's owner, or the directly attached-to object). |
| `DynamicArray<TUsePointer<GameObject>> GetAttachedObjects()` / `WorldComponent::GetAttachedObjects()` | Children, one level deep. Non-owning — a destroyed parent detaches its children, it does not destroy them. |
| `bool IsAttachedToObject(GameObject*)` | Walks the whole chain (both link kinds); the cycle guard for the attach calls. |
| `void AttachToSkeletalMeshComponent(SkeletalMeshComponent*, const String& attachPoint)` | Wrapper over `AttachToComponent(..., SnapToTarget)`, kept for existing content. |

**World vs relative transform on `GameObject`** — `GetObjectLocation/Rotation/Scale` and their setters are **world** (unchanged meaning; the setters fold a world value back into the parent's space when attached). `GetRelativeLocation/…` and `SetRelativeLocation/…` are the offset from the attach parent, which is what scene JSON stores. While unattached the two are the same value, and the world getters return the stored fields verbatim rather than decomposing a matrix. `GetObjectWorldMatrix()` = attach-parent frame (socket frame when a socket is set) × local, rebuilt lazily; invalidation is pushed by `MarkWorldMatrixForRegeneration()` down through components and attached objects, and — for bone sockets, which change with the pose and have no setter — by `RenderSnapshotBuilder::EvaluateSkeletalPose` after each pose rebuild.

## Ścieżki / system — `PluEngine/PluUtils.h` (`namespace Plu`)

| Funkcja | Opis |
|---|---|
| `PathW GetEngineResourcesDir()` | Katalog zasobów silnika (`PLU_PROJECT_ROOT` w dev, obok exe w dystrybucji). |
| `PathW GetExePath()` | Pełna ścieżka do bieżącego pliku wykonywalnego (Win/Linux). `inline`. |
| `Path GetSystemUserPath()` | Katalog domowy użytkownika (`HOME` / `USERPROFILE`). |
| `Path GetSystemTempDir()` | System directory for temporary files, no trailing separator. Linux: `TMPDIR` if set and absolute, otherwise `/tmp`; Windows: `GetTempPathW`. Does not create anything — callers add their own subdirectory. |
| `UInt64 GetFileEditTime(const Path&)` / `(const PathW&)` | Last modification time of a file or directory (symlinks followed), nanoseconds since the Unix epoch; `0` if it cannot be read (missing file, no access). Thread-safe. Resolution is the file system's (100 ns on Windows), so compare values instead of expecting exact nanoseconds. |
| `bool FileExists(const Path&)` / `(const PathW&)` | Whether the path leads to an existing file. Symlinks are followed (a broken one gives `false`); a directory or an inaccessible path gives `false`. Thread-safe, never throws. |

## Disk I/O — `PluEngine/Managers/DiskManager.h` (`namespace Plu`)

`DiskManager` (statyczne): `SaveJson(StringW, json)`, `LoadJson(PathW) -> optional<json>`, `SaveText(StringW, String) -> bool` (writes already-formatted text verbatim, e.g. CSV dumps).

Binarne pliki: **`BinaryFileWriter` / `BinaryFileReader`** — scoped (RAII), zamykają plik w destruktorze; `CloseFile()` ręcznie (zwraca `bool` sukcesu). Non-copyable, movable. 256 KB bufor stdio (`setvbuf`). Konstruktor lub `OpenFile()` przyjmuje `Path` **lub** `PathW`. `HasError()` sygnalizuje short write/read, a `GetLastError()` zwraca opis przyczyny (errno + diagnoza ścieżki: brak katalogu nadrzędnego, plik to katalog, read-only, pusty plik, truncated stream, brak miejsca przy flushu). Preferuj zamiast surowego `fopen`/`fwrite`.

| Metoda | Opis |
|---|---|
| `OpenFile(Path\|PathW)` / `CloseFile()` | Otwórz / zamknij (auto-close w dtorze). |
| `Write(const T&)` / `Read(T&)` | Pojedyncza wartość POD (trivially copyable). |
| `WriteArray(const T*, count)` / `ReadArray(T*, count)` | Ciągła tablica POD. |
| `Write(void*, size)` / `Read(void*, size)` | Surowe bajty. |
| `WriteString(String)` / `ReadString(String&)` | String z prefiksem długości (`UInt32` + bajty UTF-8). |
| `IsOpen()` / `HasError()` | Stan pliku / flaga błędu. |
| `GetLastError()` | `const String&` — czytelny powód ostatniego błędu (open/read/write/close); pusty gdy brak. |

## Rejestr assetów — ścieżki (editor-only) — `PluEngine/Assets/EngineAssetManager.h`

Assety są w rejestrze trzymane po UUID **i** po ścieżce (`mAssetPathMap`, `mAssetPathByUUIDMap`, `AssetDescriptor::AssetPath/AssetName`). Przesunięcie pliku na dysku bez aktualizacji rejestru zostawia martwe ścieżki, więc:

| Metoda | Opis |
|---|---|
| `void RelocateAssets(const Path& oldPath, const Path& newPath)` | Po zmianie nazwy / przeniesieniu pliku assetu **albo całego katalogu** przepisuje ścieżki w rejestrze (UUID bez zmian, więc referencje działają dalej). Sama nie rusza dysku — wołaj po udanym `std::filesystem::rename`. |
| `bool AnyAssetsUnderDirectory(const Path& directory) const` | Czy w katalogu (rekurencyjnie) siedzi choć jeden zarejestrowany asset. Używane m.in. do blokowania kasowania folderu z assetami. |

## Images / textures — `PluEngine/AssetTypes/Image/ImageInfo.h`, `PluEngine/AssetPipeline/Textures/TextureImporter.h` (`namespace Plu`)

`ImageInfo` is the texture asset (`IAssetData`, type name `"ImageInfo"` in the `.plubin` header): decoded 8-bit pixels, tightly packed, **top row first** (no vertical flip — Vulkan convention), 1–4 channels (R / RG / RGB / RGBA). Decoding goes through ImageMagick, which only `PluAssetTypes` links; `TextureImage` (PluRender) uploads an `ImageInfo` to the GPU.

| Function | Description |
|---|---|
| `void InitializeImageRuntime()` | Initialises ImageMagick. Called once by `Application::EngineInit`; do not call it again. |
| `static TOwningPointer<ImageInfo> ImageInfo::LoadFromFile(const Path& path, ImageLoader loader = Magick, const ImageLoadOptions& options = {})` | Decodes an image file. Null (and a log line) on failure. `ImageLoadOptions::OptimizeChannels` (default on) drops channels the image does not use — grayscale → 1 channel, no alpha → no alpha channel; off = always RGBA. `Flip` mirrors vertically. `ImageLoader::STBI` is not implemented yet. |
| `static TOwningPointer<ImageInfo> ImageInfo::LoadFromMemory(const UInt8* data, UInt64 size, ...)` | Same, from an encoded blob in memory (PNG/JPG/... embedded in a model). |
| `static TOwningPointer<ImageInfo> ImageInfo::FromPixels(UInt32 w, UInt32 h, UInt32 channels, ImageContents contents, DynamicArray<UInt8>&& pixels)` | Wraps already decoded pixels (asserts `pixels.Size() == w*h*channels`). |
| `GetWidth()` / `GetHeight()` / `GetChannels()` / `GetPixels()` / `GetMemorySize()` / `IsGrayscale()` / `HasAlpha()` | Accessors; `GetMemorySize()` = pixel bytes. |
| `bool TextureImport::ImportTexture(const PathW& origin, const PathW& outPath)` | Source image → `ImageInfo` `.plubin` (new UUID). `ImportTextureFromMemory(data, size, outPath)` does the same for an embedded blob. |
| `TOwningPointer<ImageInfo> TextureImport::LoadTexture(const PathW& path)` | Reads an `ImageInfo` `.plubin` (UUID included); null if it is missing, truncated or another type. |

## Import meshy z Assimp — `PluEngine/Assets/AssetLoaders/Mesh/MeshProcessing.h` (`namespace Plu::MeshProcessing`)

Wspólny kod konwersji sceny Assimp → geometria silnika, używany przez importer static **i** skeletal mesha (nie duplikuj tego w nowych importerach). Packery zapisują atrybuty w formacie wierzchołka `Vertex` (patrz `SetupStaticMeshGL`).

| Funkcja | Opis |
|---|---|
| `UInt32 PackNormal(const Vec3&)` | Normalna → spakowane `10_10_10_2` (signed). |
| `UInt32 PackTangent(const Vec3&, float sign)` | Tangent + handedness (`sign` = ±1) → `10_10_10_2`. |
| `UInt16 PackUV(float)` | UV (clamp 0..1) → 16-bit unorm. |
| `UInt32 PackColor(const aiColor4D&)` | RGBA → spakowane `RGBA8`. |
| `glm::mat4 AssimpToGLM(const aiMatrix4x4&)` | Macierz Assimp → GLM (column-major). |
| `void EnsureAssimpLoggerAttached()` | Jednorazowo mostkuje logger Assimpa do logów silnika. |
| `template ProcessMeshGeometry<VertexT>(aiMesh*, DynamicArray<VertexT>& verts, DynamicArray<UInt32>& indices, UInt16& matIdx, float scale, bool flipUVs, const glm::mat4& transform, bool isMerging)` | Wypełnia atrybuty bazowego `Vertex` jednego mesha. `VertexT` może dziedziczyć po `Vertex` (np. `SkeletalVertex` — skinning dopisujesz osobnym przebiegiem). `isMerging` przesuwa indeksy o aktualny rozmiar bufora. |
| `template ProcessNode<MeshDataT>(aiNode*, const aiScene*, DynamicArray<MeshDataT>& meshes, float scale, bool flipUVs, bool merge, const glm::mat4& parentTransform, DynamicArray<String>& meshNames)` | Rekurencyjnie chodzi po hierarchii nodów, akumuluje transformy, produkuje `MeshDataT` per mesh (lub jeden scalony przy `merge`). `MeshDataT` musi mieć `.Vertices`/`.Indices`/`.MaterialIndex`. |

## Skeleton — `PluEngine/AssetTypes/Skeleton/Skeleton.h` (`namespace Plu`, metody `Skeleton`)

Kolejność palety = **DFS pre-order** po drzewie `RootNode`, licząc **tylko** węzły `SkeletonBone` (zwykłe `SkeletonNode` pomijane, ale schodzi się przez nie w dół). Ta kolejność jest tym, do czego odnoszą się `SkeletalVertex::BoneIndices` (indeks z importu, stabilny po (de)serializacji). Funkcje zwracają **kopie** przez `out`-wskaźnik (czyszczony na starcie, `null` ignorowany) — animacja modyfikuje kopie, nie psuje współdzielonego assetu.

`Skeleton::ImportScale` to jednorodna skala, w której rig został zapieczony przy imporcie (`SkeletalMeshImportOptions::Scale`) — macierze węzłów już ją niosą, pole jest zapisem *którą*. Przy imporcie na istniejący rig (`SkeletonToUse`) importer domyślnie bierze skalę **ze szkieletu**, nie z opcji, więc literówka w polu `Scale` nie wrzuci mesha/klipu do innej przestrzeni niż jego szkielet (rozbieżność = warning). Gdy plik źródłowy naprawdę ma inne jednostki niż plik riga (rig w cm, klip w metrach), odznacza się `SkeletalMeshImportOptions::UseSkeletonImportScale` i wtedy wygrywa wpisana wartość — to ona zna jednostki tego pliku. Szkielety sprzed wersji 3 formatu wczytują się z `1.0`.

| Funkcja | Opis |
|---|---|
| `void Skeleton::CreateBonePalette(DynamicArray<TOwningPointer<SkeletonBone>>* out) const` | Płaska paleta kopii kości, **index-aligned z `SkeletalVertex::BoneIndices`**. Kopie samodzielne (`Children` puste) — to bufor skinningu podawany do shadera. Filtruj sloty po `BoneWeights[i] > 0` (index 0 przy pustym slocie ≠ prawdziwa kość 0). |
| `void Skeleton::CreateNodePalette(DynamicArray<TOwningPointer<SkeletonNode>>* out) const` | Paleta kopii **wszystkich** węzłów (kości i zwykłych) w DFS pre-order, z **zachowaną hierarchią** (`Children` na kopiach). Animowalne drzewo robocze do liczenia transformów globalnych; `out[0]` = kopia roota. |
| `Matrix4 SkeletonAttachPoint::GetLocalMatrix() const` | Transform attach pointa względem węzła-rodzica: `translate(RelativeLocation) * rotate(RelativeRotation)` (bez skali). Złóż z globalną macierzą rodzica (`Skeleton::AttachPoints` trzyma je po nazwie), żeby dostać pozycję w świecie. |
| `bool SkeletalMeshComponent::TryGetAttachPointWorldMatrix(const String& name, Matrix4& out)` | Pełna ramka świata attach pointa (`componentWorld * parentNodeGlobal * attachPointLocal`), liczona z **pozy z ostatniego builda snapshotu** — więc śledzi animację i live posing za darmo. `false`, gdy brakuje mesha/attach pointa/rodzica albo snapshot jeszcze nie poszedł. Bierz to zamiast pary `GetAttachPointLocationInWorld`/`GetAttachPointRotationInWorld`, gdy potrzebujesz całej bazy (np. doczepienie obiektu). |
| `Vec3 SkeletalMeshComponent::WorldLocationToNodeSpace(String nodeName, Vec3 worldLocation)` (`PLU_FUNCTION(PyExport)`) | Re-expresses a world-space location in the posed frame of skeleton node `nodeName`, using the world matrix **from the last pose build** (`CachedPoseWorldMatrix`), not the live one — inside `OnPreEvaluateAnimGraph` everything derived from poses is one frame stale, and the matching epoch makes that staleness cancel for anything riding the node rigidly. Built for feeding Bone-space graph goals (`EIKGoalSpace::Bone`); returns the input unchanged when the mesh/node/pose is missing. |
| `Vec3 SkeletalMeshComponent::WorldRotationToNodeSpace(String nodeName, Vec3 worldRotationDegrees)` (`PLU_FUNCTION(PyExport)`) | Rotation variant of the above; euler degrees both ways. |
| `Vec3 SkeletalMeshComponent::GetNodeLocation(String nodeName, NodeSpace space)` / `GetNodeRotation(...)` (`PLU_FUNCTION(PyExport)`) | Posed transform of any skeleton node (by node name — not an attach point) from the **last pose build**. `NodeSpace::COMPONENT` = skeleton space (root-relative, ignores where the component is), `LOCAL` = relative to the parent node, `WORLD` = live component world matrix × posed global (same pairing as attach points). Rotation in euler degrees (`glm::eulerAngles`, the inverse of the engine's rotation setters). Zero when the mesh/node/pose is missing. |
| `bool SkeletalMeshComponent::TryGetNodeTransform(const String& nodeName, NodeSpace space, BoneTransform& out)` | C++ resolve behind the pair above; full `BoneTransform` (location, rotation, scale). `false` when the mesh/node/pose is missing. |

### Płaska poza — `SkeletonPoseLayout`

Drzewo `RootNode` zostaje **formą źródłową** (import, serializacja, panele edytora chodzą po nim). `SkeletonPoseLayout` to jego **pochodna** forma adresowana indeksami, po której liczy się pozę co klatkę — bez hashowania nazw, bez `dynamic_cast`, bez rekursji.

Węzły w **DFS pre-order**, więc `ParentIndex[i] < i` — transformy globalne wychodzą jednym przelotem do przodu (rodzic zawsze gotowy przed dzieckiem). `BoneSlot` numeruje kości w tej samej kolejności co `CreateBonePalette`, więc **jest zgodny z `SkeletalVertex::BoneIndices`** — przy zmianie jednego trzeba ruszyć drugie.

Wszystkie pola to POD (żadnych `TOwningPointer`/`TUsePointer`), więc **zbudowany layout wolno czytać z worker threadów**; samo budowanie jest main-only.

| Funkcja / pole | Opis |
|---|---|
| `const SkeletonPoseLayout& Skeleton::GetPoseLayout() const` | Płaski widok szkieletu, budowany leniwie przy pierwszym użyciu i cache'owany na asset (zależy tylko od hierarchii, więc **współdzielony przez wszystkie instancje**). Pusty layout, gdy `RootNode` == null. |
| `void Skeleton::InvalidatePoseLayout() const` | Zrzuca cache. Potrzebne **tylko** kodowi, który edytuje `RootNode`/`Children` w miejscu po użyciu szkieletu (ścieżki importu). |
| `Int32 SkeletonPoseLayout::FindIndex(const String& nodeName) const` | Nazwa → indeks węzła, `-1` gdy nie ma. Do kroków bindujących (attach pointy, override'y pozy, tracki), które rozwiązują nazwę **raz** i dalej jadą na indeksie. |
| `void SkeletonPoseLayout::MakeBindPose(Pose& out) const` | Kopia bind pose w rozmiarze layoutu. Punkt startowy dla grafu, który nadpisuje tylko część kości. |
| `void SkeletonPoseLayout::ComposeGlobals(const Pose& local, Pose& outGlobal) const` | Poza lokalna (parent-space) → poza w przestrzeni szkieletu, jednym przelotem do przodu. `out` **nie może** aliasować `local`. Krótsza poza wejściowa dopełniana bind pose. |
| `void SkeletonPoseLayout::BuildBonePalette(const Pose& global, DynamicArray<std::pair<Matrix4,Matrix4>>& out) const` | Poza globalna → pary `(OffsetMatrix, globalMatrix)` pod shader, tylko kości, w kolejności `CreateBonePalette`. **Jedyne miejsce, gdzie transformy stają się macierzami — trzymać je na końcu łańcucha.** |
| `void SkeletonPoseLayout::BuildSubtreeMask(Int32 rootIndex, float insideWeight, float outsideWeight, DynamicArray<float>& outWeights) const` | Per-node blend weights for layered/masked blending: `rootIndex` and its whole subtree get `insideWeight`, every other node gets `outsideWeight`. One forward pass (DFS pre-order). `rootIndex < 0` → the whole mask is `outsideWeight`. Feeds `BlendPosesMasked` — used by `AnimLayeredBlendPerBoneNode`. |
| `ParentIndex[i]` / `BoneSlot[i]` | Indeks rodzica (`-1` = root) / slot w palecie skinningu (`-1` = węzeł nie-kość). |
| `LocalMatrix[i]` / `OffsetMatrix[i]` | Bind-pose local jak zaimportowany / inverse bind (identity tam, gdzie `BoneSlot < 0`). |
| `LocalBindTransform[i]` | `LocalMatrix[i]` zdekomponowany raz przy budowie — bind pose w formie, w której pracuje reszta pipeline'u. Fallback dla węzłów, których nie napędza żaden track. |
| `NodeName[i]` / `NameToIndex` | Nazwy do diagnostyki i bindowania — **nie tykać w pętli per-klatka**. |
| `Pose SkeletalMeshComponent::PosedGlobalTransforms` | Poza w przestrzeni szkieletu (root-relative) per **węzeł**, indeksowana indeksem z `SkeletonPoseLayout` (`CachedBonePalette` to wersja tylko-kości, macierzowa, pod shader). Producent: `RenderSnapshotBuilder`. Pusta do pierwszej ewaluacji; przeżywa trafienie w cache pozy. |

### Bone picker — `PluEngine/Animation/BoneRef.h` (`namespace Plu`)

`struct PLU_API BoneRef { String Name; }` — a reference to a skeleton node *by name*, same pattern as
`CollisionProfileRef`: a distinct type (not a bare `String`) so the editor renders a bone-hierarchy
dropdown via `TypeSerializer<BoneRef>` instead of a plain text field. Serializes as just the name.
Empty `Name` means "unset" — nodes using it (e.g. `AnimLayeredBlendPerBoneNode`, `AnimTransformBoneNode`)
treat `SkeletonPoseLayout::FindIndex(Bone.Name) < 0` as "nothing to do".

| Funkcja | Opis |
|---|---|
| `bool BoneRefEditorControl(void* value, const String& name)` | Editor-only (`PLU_ENGINE_EDITOR_BUILD`) combo widget: empty filter shows the skeleton hierarchy as an indented tree (`TreeNodeEx`, built once per popup open from `SkeletonPoseLayout::ParentIndex`); typing a filter switches to a flat case-insensitive `Selectable` list. |
| `void SetBonePickerSkeleton(Skeleton*)` / `Skeleton* GetBonePickerSkeleton()` | The skeleton bone pickers list nodes from. `BoneRef`'s `TypeSerializer::EditorControl` gets a bare `void*` and has no way to reach its owning node/asset, so the details panel sets this for the duration of drawing a node's properties (same trick as `ActiveCollisionConfig()` for `CollisionProfileRef`). Null → picker renders disabled. See `AnimationGraphDetailsPanel::OnUpdate`. |

## BoneTransform / Pose — `PluEngine/Animation/BoneTransform.h` (`namespace Plu`)

**Waluta całego pipeline'u animacji.** Klucze animacji są autorowane jako `Vec3`/`Quaternion`, każdy node grafu blenduje w tej formie, a konwersja do `Matrix4` następuje **dokładnie raz**, na samym końcu (`SkeletonPoseLayout::BuildBonePalette`). Macierze są i droższe w składaniu, i nie da się ich sensownie interpolować — nie wprowadzaj ich wcześniej.

`Rotation` to **kwaternion**, a nie Euler w stopniach jak `Vec3` rotacje w reszcie silnika (`GetForwardVector`, rotacja `GameObject`) — unikanie interpolacji kątów Eulera jest powodem istnienia tego typu.

`Pose` = `DynamicArray<BoneTransform>`, indeksowana indeksem węzła z `SkeletonPoseLayout` (wszystkie węzły, nie tylko kości). Lokalna albo w przestrzeni szkieletu — zależnie od tego, co ją wyprodukowało.

| Funkcja | Opis |
|---|---|
| `Matrix4 BoneTransform::ToMatrix() const` | `translate(Location) * mat4_cast(Rotation) * scale(Scale)`, bez budowania trzech macierzy po drodze. |
| `static BoneTransform BoneTransform::FromMatrix(const Matrix4&)` | Rozkład na T/R/S. **Shear jest gubiony** (nie da się go wyrazić) — dokładne dla bind pose i kluczy animacji, stratne dla macierzy ze skosem. Lustrzane odbicie (ujemny wyznacznik) ląduje w `Scale.x`, żeby `Rotation` została prawdziwą rotacją. |
| `BoneTransform BoneTransform::Compose(const BoneTransform& child) const` | Składanie hierarchii: `this` = rodzic, wynik = `parent.ToMatrix() * child.ToMatrix()` bez macierzy. **Uwaga:** niejednorodna skala rodzica + obrócone dziecko dają shear, którego T/R/S nie wyrazi → wynik przybliżony (to samo ograniczenie ma `FTransform` w UE). Jednorodna skala zawsze dokładna. |
| `BoneTransform BoneTransform::Inverse() const` | Transform odwrotny. Niezdefiniowany przy zerowej składowej `Scale`. |
| `Vec3 BoneTransform::TransformPoint(const Vec3&) const` | Punkt przez transform (skala → rotacja → translacja). |
| `void BoneTransform::NormalizeRotation()` | Renormalizuje `Rotation`. Długie łańcuchy blendów kumulują dryf — warto wołać, zanim poza opuści graf. |
| `BoneTransform BlendTransforms(const BoneTransform& a, const BoneTransform& b, float alpha)` | `alpha` 0 → `a`, 1 → `b`. Lokacja i skala lerp, rotacja **slerp najkrótszym łukiem**. |
| `BoneTransform BlendTransformsAdditive(const BoneTransform& base, const BoneTransform& additive, float alpha)` | Delta addytywna na wierzchu `base` (rotacja składana, lokacja i skala dodawane), skalowana `alpha`. Pod warstwy addytywne — aim offset, przechył, odrzut. |
| `void BlendPoses(const Pose& a, const Pose& b, float alpha, Pose& out)` | Wersja na całą pozę. `out` może aliasować `a`/`b`. Różne rozmiary → clamp do krótszego (degradacja zamiast asercji). |
| `void BlendPosesAdditive(const Pose& base, const Pose& additive, float alpha, Pose& out)` | Wersja addytywna na całą pozę. |
| `void BlendPosesMasked(const Pose& a, const Pose& b, const DynamicArray<float>& boneWeights, float defaultAlpha, Pose& out)` | **Maski kości / blending warstwowy** (np. górna połowa z jednej animacji, nogi z drugiej). `boneWeights[i]` = alpha dla węzła `i`; węzły poza zakresem tablicy dostają `defaultAlpha`. |

## Animacje szkieletowe — `PluEngine/AssetTypes/Animation/SkeletalAnimation.h` (`namespace Plu`, metody `AnimationTrack`)

Track trzyma klucze per kanał (`LocationKeys`/`RotationKeys`/`ScaleKeys`), **posortowane rosnąco po `Timestamp`** (ticki Assimpa). Samplery robią binary search + interpolację między sąsiednimi kluczami i clampują poza zakresem. Kanał może być pusty (FBX pivot-split) — wtedy zwracany jest `fallback` (domyślnie komponent identity).

| Funkcja | Opis |
|---|---|
| `Vec3 AnimationTrack::GetLocationAtTime(double timeTicks, const Vec3& fallback = Vec3(0)) const` | Lokacja w czasie (ticki), lerp między kluczami. |
| `Quaternion AnimationTrack::GetRotationAtTime(double timeTicks, const Quaternion& fallback = identity) const` | Rotacja w czasie, **slerp** + normalizacja. |
| `Vec3 AnimationTrack::GetScaleAtTime(double timeTicks, const Vec3& fallback = Vec3(1)) const` | Skala w czasie, lerp między kluczami. |
| `void AnimationTrack::SortKeys()` | Sortuje wszystkie trzy tablice kluczy po `Timestamp` — wołać po ręcznym wypełnieniu tablic (samplery tego wymagają). |
| `const DynamicArray<const AnimationTrack*>& Animation::GetTrackBinding(const Skeleton&) const` | Tracki rozwiązane po indeksach węzłów z `SkeletonPoseLayout`: `[i]` = track napędzający węzeł `i`, `nullptr` gdy animacja go nie rusza. **Bierz to zamiast `Tracks.Find(nazwa)` w pętli per-klatka.** Budowane raz, cache'owane na jeden szkielet naraz, współdzielone przez wszystkie komponenty grające tę animację. Main-only. |
| `double Animation::GetDurationSeconds() const` | Clip length in seconds (`FramesAmount / FramesPerSecond`); 0 for an empty or FPS-less clip. |
| `bool SampleAnimationPose(const Animation&, const Skeleton&, double timeSeconds, bool loop, Pose& outPose)` | **The one "sample a clip into a local pose" routine** — bind pose, then every node the clip animates (via `GetTrackBinding`). `loop` wraps the time into the clip, otherwise clamps (holds the first/last frame). `false` + empty pose when the skeleton has no valid layout. Used by `AnimSampleNode` and `AnimBlendSpaceNode`; main-only (track binding cache). |
| `void Animation::InvalidateTrackBinding() const` | Zrzuca binding. Dodanie/usunięcie tracka wykrywa się samo (po `Tracks.Size()`), ale **edycja istniejącego tracka w miejscu już nie** — wtedy zawołać ręcznie (tak samo jak `CachedPoseValid` na komponencie). |

## Node graph (reużywalny) — `PluEngine/NodeGraph/` (`namespace Plu`)

Generyczny szkielet grafu nodeów oparty na refleksji (patrz `project_nodegraph_system` w pamięci). Node = zreflektowana klasa polimorficzna (`PLU_STRUCT`, **nie** EngineObject). Domena (np. animacja) dziedziczy `GraphNode`/`NodeGraph`. **Nody i linki NIE są `PLU_PROPERTY`** — generyczny serializer tablicy gubi podtyp; zamiast tego jedzie `NodeGraphSerializer`.

| Funkcja / typ | Opis |
|---|---|
| `struct NodePin { String Name; EPinDirection Direction; EPinCategory Category; String TypeId; String Label; }` | Pin runtime (budowany, nie serializowany). `Flow` = drut domenowy (TypeId np. `"Pose"`), `Data` = wartość (TypeId = nazwa typu z refleksji, np. `"float"`). `Label` (optional, display only) — the editor shows `GetLabel()` (= `Label`, or `Name` when empty); links still address the pin by `Name`, so a label can change freely (e.g. `AnimBlendSpaceNode` labels its `"X"`/`"Y"` pins with the blend space's axis names). |
| `static bool NodePin::CanConnect(a, b)` | Reguła łączenia: przeciwne `Direction` ∧ ta sama `Category` ∧ ten sam `TypeId`. |
| `struct NodeLink { PluUUID FromNode; String FromPin; PluUUID ToNode; String ToPin; }` | Łącze trwałe po tożsamości (Uuid+nazwa pinu), nie po ephemeral id edytora. |
| `GraphNode` (`PLU_STRUCT(Abstract)`) | Baza node'a: `PluUUID Uuid`, `InputPins`/`OutputPins`, `virtual void BuildPins()`, `virtual String GetDisplayName()`, `void BuildDataPinsFromReflection()` (dodaje Data-piny z `PLU_PROPERTY` typów: float/double/bool/int/Int*/UInt*/Vec2-4), `NodePin* FindPin(name, dir)`, `virtual bool ArePinsStale() const` (pins depend on data outside the node that changed since `BuildPins()` — e.g. another asset; `AnimationGraphViewportPanel` polls it every frame and does `RebuildAllPins()` + `PruneInvalidLinks()`). Tu też siedzi kontrakt data-pinów (`EvaluateDataOutput` / `ReadDataPin<T>`, niżej) — celowo na warstwie generycznej, nie na bazie domenowej, żeby node'y wartościowe działały w każdym grafie. |
| `NodeGraph : IAssetData` (`PLU_STRUCT`) | Właściciel: `DynamicArray<TOwningPointer<GraphNode>> Nodes` + `DynamicArray<NodeLink> Links`. API: `AddNode(TypeInfo*)`, `RemoveNode(uuid)`, `Connect(fromNode,fromPin,toNode,toPin)` (waliduje + 1 źródło na input), `Disconnect(link)`, `FindNode(uuid)`, `GetLinkSource(toNode,toPin)` (węzeł zasilający dany pin wejściowy, `nullptr` gdy odłączony — baza pod traversal), `FindInputLink(toNode,toPin)` (samo łącze, nie tylko węzeł-źródło — potrzebne, gdy trzeba też nazwy pinu źródłowego, np. odczyt data-pinów; `GetLinkSource` jedzie teraz przez to), `RebuildAllPins()`, `PruneInvalidLinks()`, `virtual TypeInfo* GetNodeBaseType()` (rodzina domenowa), `virtual bool AcceptsNodeType(TypeInfo*)` (paleta + `AddNode`). |
| `NodeGraphSerializer::Save(NodeGraph&, JSON&)` / `Load(dc, NodeGraph&, JSON&)` | Polimorficzny zapis/odczyt nodeów (`typeName`+`fields` przez `TypeSerializer<TypeInfo*>`) + linków. Wołać z loadera assetu (patrz `AnimationGraphAssetLoader`). |

Edytorowa warstwa canvasu (reużywalna, editor-only): `Editor/NodeGraph/` — `NodeGraphEditor::Draw(graph, onModified)` (rysowanie/łączenie/usuwanie/paleta/selekcja/layout), `NodeViewRegistry` + `INodeView`/`DefaultNodeView` (custom rysowanie per typ node'a). Pozycje nodeów = sidecar `<asset>.layout.json`, poza runtime assetem.

Paleta „Add Node" (`NodeGraphEditor::DrawAddNodeMenu`) buduje się z refleksji: każdy nieabstrakcyjny typ, który przechodzi `NodeGraph::AcceptsNodeType` (minus `SetPaletteTypeFilter`). Wpisy są sortowane i grupowane w podmenu po kategorii, plus filtr tekstowy na górze (przy aktywnym filtrze — jedna płaska lista `Kategoria > Etykieta`). **Kategoria wynika z hierarchii typów** — tabela `kPaletteCategories` w `NodeGraphEditor.cpp` mapuje nazwę bazy (`MathGraphNode` → „Math", `AnimGraphNode` → „Animation", …) i szuka jej w całym łańcuchu `BaseType`, więc pośrednie bazy (`MathBinaryNode`) nie psują grupowania. Nowa rodzina node'ów = nowa baza + jeden wiersz w tej tabeli. Etykieta = `TypeName` bez prefiksu kategorii i sufiksu `Node`, rozbite po CamelCase (`ConvertIntToFloatNode` → „Int To Float").

### Data-piny i node'y wartościowe (`PluEngine/NodeGraph/GraphValue.h`, `Nodes/`)

Warstwa liczenia wartości w grafie — domenowo neutralna, więc te same node'y działają w AnimGraphie i w każdym przyszłym grafie (`NodeGraph::AcceptsNodeType` przepuszcza `DataGraphNode` zawsze, obok własnej rodziny domenowej). **Piny nie mają żadnych niejawnych konwersji** (`NodePin::CanConnect` to porównanie stringów) — przejście między typami tylko przez node'y Convert.

| Funkcja / typ | Opis |
|---|---|
| `struct GraphEvalContext { NodeGraph* Graph; DynamicArray<PluUUID> DataEvalStack; virtual ~ }` | Baza kontekstu ewaluacji (domenowe konteksty, np. `AnimEvalContext`, dziedziczą ją). Polimorficzna, żeby node domenowy mógł zejść `dynamic_cast`-em po swoje dodatki (tak `AnimVariableNode` sięga po `Instance`). `DataEvalStack` = stos anty-cyklowy, obsługiwany w całości przez `ReadDataPin`. |
| `virtual bool GraphNode::EvaluateDataOutput(GraphEvalContext&, pinName, typeId, void* outValue)` | Wystawia wartość swojego data-outputu (zapis do `outValue`, storage typu `typeId`); zwraca czy się udało. Domyślnie `false`. Nadpisuje każdy node produkujący wartość. |
| `template<T> T GraphNode::ReadDataPin(GraphEvalContext&, pinName, const T& fallback) const` (protected) | Odczyt data-inputu: po linku do źródła, `EvaluateDataOutput` z `TypeId` **własnego** pinu. Pin odłączony / brak źródła / niezgodny typ / **wykryty cykl** → `fallback`. **Wzorzec każdego node'a z data-pinem: czytaj przez `ReadDataPin`, własne pole jako fallback** (`AnimBlendNode::Alpha`, `MathAddNode::A`). Ewaluacja jest pull-based, bez memoizacji — diament liczy oba ramiona dwa razy. |
| `enum class EGraphValueType { Float, Int, Bool, Vec3 }` + `struct GraphValue` | Wartość o typie wybieranym w runtime: `Type` + pola `Float/Int/Bool/Vector`, `PinTypeId(type)` (`"float"`/`"int"`/`"bool"`/`"Vec3"` — te same nazwy co typy zmiennych AnimGrafu, więc kolory pinów i wpinanie zmiennych działają same) i `CopyTo(dst, typeId)`. **Nie jest zreflektowany** — jedzie ręcznym `TypeSerializer<GraphValue>` (jak `glm::vec3`), który w details panelu rysuje **tylko** widget aktywnego typu. |
| `DataGraphNode` (`PLU_STRUCT(Abstract)`) | Baza node'a wartościowego: `PLU_PROPERTY EGraphValueType ValueType` (wildcard — jeden typ node'a zamiast jednego na (operacja, typ)), `SupportedTypes()` (maska `TypeBit(...)`, `ClampValueType()` przyciąga `ValueType` do wspieranego), `AddValueInput/Output(name, type)`, `EvalBinary<Op>`/`EvalUnary<Op>` (dispatch po `ValueType` na funktory z `Nodes/GraphNodeMathOps.h`), `IsOutput(pin, typeId, expectedPin, expectedType)`, `OperationName()` (tytuł node'a = operacja + aktywny typ, np. „Add (Vec3)"). Kategorie: `MathGraphNode`, `VectorGraphNode`, `LogicGraphNode`, `ConvertGraphNode`. |
| `Nodes/MathNodes.h` | `MathAdd/Subtract/Multiply/Divide/Min/Max` (baza `MathBinaryNode`, piny `A`/`B`→`Result`), `MathAbs/Negate` (`MathUnaryNode`), `MathClamp` (`Value`/`Min`/`Max`), `MathLerp` (`A`/`B` + zawsze-float `Alpha`), `MathConstant`. Wildcard Float/Int/Vec3 (Constant + Select także Bool, Lerp bez Int). Vec3 `*`/`/` są **po składowych**; dzielenie przez zero daje 0 zamiast inf/NaN. |
| `Nodes/VectorNodes.h` | Stałotypowe: `VectorScale` (Vec3×float), `VectorLength`, `VectorNormalize` (zero → zero, nie NaN), `VectorDot`, `VectorCross`, `VectorDistance`, `VectorMake` (X/Y/Z→Vec3), `VectorBreak` (Vec3→X/Y/Z, jedyny node z wieloma data-outputami). |
| `Nodes/LogicNodes.h` | `LogicAnd/Or/Not` (bool), `LogicGreater/Less/Equal` (operandy wildcard Float/Int, wyjście bool; równość floatów z epsilonem 1e-4), `LogicSelect` (`Condition ? A : B`, dowolny typ — **bez short-circuitu**, oba ramiona się liczą). |
| `Nodes/ConvertNodes.h` | `ConvertIntToFloat`, `ConvertFloatToInt` (obcina do zera). Jedyna droga między typami pinów. |

**Dodanie nowego node'a wartościowego:** `PLU_STRUCT()` + dziedziczenie po odpowiedniej kategorii, `BuildPins()` (piny) i `EvaluateDataOutput` — nic więcej (brak fabryki, brak CMake, brak rejestracji w palecie; generator refleksji ogarnia resztę). Kilka node'ów w jednym nagłówku jest OK — generator robi jeden `*.generated.h` na **plik**. **Uwaga:** własność zmieniająca topologię pinów wymaga `RebuildAllPins()` + `PruneInvalidLinks()` po edycji (robi to details panel AnimGrafu).

### AnimGraph — runtime ewaluacji (`PluEngine/AssetTypes/AnimationGraph/`)

Traversal + sampling/blend, zaimplementowane 2026-07-21 (wcześniej stuby). Bezstanowe: każde wywołanie liczy pozę od zera z `AnimEvalContext::TimeSeconds`, nic nie jest cache'owane na węźle/grafie.

**Per-instance node state (2026-10-14):** a node that needs state surviving between evaluations (sync phase, smoothed input — later state machines) keeps it in the evaluating `AnimGraphInstance`, never on the node (the node lives on the shared asset): `context.Instance->GetNodeState<MyState>(Uuid.getUUID())`, `MyState : AnimNodeRuntimeState`. Advance time-based state by `AnimEvalContext::DeltaSeconds`, and only when `state.LastEvaluationId != context.EvaluationId` (a node feeding two consumers is evaluated twice per graph evaluation). Without an `Instance` there is no state — fall back to something derived from `TimeSeconds`. See `AnimBlendSpaceNode`.

| Funkcja / typ | Opis |
|---|---|
| `struct AnimEvalContext : GraphEvalContext { float TimeSeconds; bool Loop; float DeltaSeconds; UInt64 EvaluationId; TUsePointer<Skeleton> TargetSkeleton; AnimGraphInstance* Instance; Matrix4 ComponentToWorld; }` | `DeltaSeconds` / `EvaluationId` are filled by `AnimationGraph::Evaluate` from the instance (graph-clock delta since the previous evaluation — 0 when paused or the clock jumped back; a per-evaluation id) and stay 0 without an `Instance`. Nie-reflected, budowany na nowo per wywołanie ewaluacji przez wołającego (`RenderSnapshotBuilder`, patrz niżej). `Graph` (z bazy) ustawia `AnimationGraph::Evaluate` — nie wypełniać ręcznie. `TargetSkeleton` może być pusty (podgląd grafu bez szkieletu) — nody wtedy zwracają pustą pozę. `Instance` = per-user wartości zmiennych (patrz sekcja "AnimGraph — instancje per użytkownik" niżej); `nullptr` = nody czytają wartości domyślne z assetu (podgląd w edytorze bez PIE). `ComponentToWorld` = world matrix of the driving component; used only by World-space nodes (`AnimTransformBoneNode`), identity when unknown (e.g. editor graph preview with no bound component — World then degenerates to Component space). |
| `Pose AnimGraphNode::EvaluateInputPose(AnimEvalContext&, const String& pinName) const` (protected) | Idzie po linku wpiętym w `pinName` do węzła źródłowego i woła jego `Evaluate`. Pin odłączony / źródło nie jest `AnimGraphNode`: fallback = bind pose z `TargetSkeleton->GetPoseLayout()` (albo pusta poza, gdy brak szkieletu). Tego używa każdy konkretny node zamiast ręcznego `GetLinkSource`+`dynamic_cast`. |
| data-piny | `ReadDataPin<T>` / `EvaluateDataOutput` mieszkają na `GraphNode` (sekcja „Data-piny i node'y wartościowe" wyżej), nie na `AnimGraphNode` — `AnimBlendNode::Alpha` czyta dokładnie tak samo jak node matematyczny. `AnimVariableNode` nadpisuje `EvaluateDataOutput`: `dynamic_cast<AnimEvalContext*>` po `Instance` (wartość żywa), fallback na `Variable` assetu. |
| `Pose AnimationGraph::Evaluate(AnimEvalContext&)` | Punkt wejścia: liniowo szuka `AnimOutputPoseNode` w `Nodes`, ustawia `context.Graph = this`, zwraca jego `Evaluate` (rekursywnie ciągnie graf w górę). Pusta poza gdy brak output node'a. |
| `AnimSampleNode::Evaluate` | `SampleAnimationPose(*AnimationAsset, *skeleton, context.TimeSeconds, context.Loop, pose)` (see the SkeletalAnimation section); no animation → bind pose. |
| `AnimBlendSpaceNode::Evaluate` | Plays a `BlendSpace` asset (section below). Inputs `ReadDataPin<float>("X"/"Y")` (Y only for a 2D space), clamped, optionally smoothed per axis (`InterpSpeedX/Y`, `InterpToF`, 0 = off) → `BlendSpace::ComputeWeights` → samples blended N-way (pairwise `BlendPoses` with `w_i / Σw_so_far`). **Phase sync:** one normalized phase per instance, advanced by `DeltaSeconds * PlayRate / cycle`, cycle = weight-averaged length of the synced samples in play; every synced sample plays at `phase * itsLength`. `ExcludeFromSync` samples play at `TimeSeconds * PlayRate`. State (`SmoothedInput`, `Phase`) lives in `AnimGraphInstance::GetNodeState`. Pins are relabelled / Y added or dropped via `ArePinsStale()` when the asset changes. |
| `AnimBlendNode::Evaluate` | `EvaluateInputPose` na pinach `"A"`/`"B"`, `ReadDataPin<float>(context, "Alpha", Alpha)` dla współczynnika, `BlendPoses(a, b, alpha, result)`. |
| `AnimBlendByBoolNode::Evaluate` | Piny pozy `"True"`/`"False"` → `"Result"`, warunek z `ReadDataPin<bool>(context, "Condition", Condition)` (bool data-pin z `BuildDataPinsFromReflection`). **Liczy tylko wybraną gałąź** (przegrana może być całym poddrzewem animacji). Przełączenie jest natychmiastowe — cross-fade w czasie (blend time z UE) wymagałby stanu per instancja, a ewaluacja grafu jest bezstanowa; płynne przejście = `AnimBlendNode` ze sterowaną `Alpha`. |
| `AnimOutputPoseNode::Evaluate` | `return EvaluateInputPose(context, "Pose")`. |
| `AnimLayeredBlendPerBoneNode::Evaluate` | Splits the skeleton at `Bone` (a `BoneRef`): everything OUTSIDE its subtree comes from pose `"A"`, `Bone` and its whole subtree from `"B"`, weighted by `ReadDataPin<float>(context, "Alpha", Alpha)`. Builds the per-node weights via `SkeletonPoseLayout::BuildSubtreeMask` and blends with `BlendPosesMasked`. With `MeshSpaceRotationBlend` (bool, also a pin) the subtree's rotations are blended in component space instead — each layered bone's local rotation is re-solved so its component-space rotation is the slerp of A's and B's, so the layer keeps B's orientation whatever A's bones above it do (e.g. a forward-facing upper body over strafe legs whose pelvis turns); locations/scales stay a parent-space blend. `BlendDepth` (int, pin too) ramps the weight in over that many levels below `Bone` (`alpha·min(1, (depth+1)/(BlendDepth+1))`) instead of a hard cut — spreads e.g. a pelvis-to-chest turn over the vertebrae. With `BlendDepth` 0 `Alpha` is a hard per-subtree weight — a sharp cut at the chosen joint. `alpha <= 0`, no `TargetSkeleton`, or `Bone` not found on the skeleton → returns `"A"` unevaluated (`"B"` can be a whole animation sub-tree, same reasoning as `AnimBlendByBoolNode`'s untaken branch). |
| `AnimTransformBoneNode::Evaluate` | Modifies one bone (`BoneRef Bone`) in-place: `Translation`/`Rotation`/`Scale` (`Vec3`, Rotation in degrees), each with its own `EBoneModifyMode` (`Ignore`/`Add`/`Replace`), authored in `EBoneTransformSpace` (`Local`/`Component`/`World`). `World` composes through `AnimEvalContext::ComponentToWorld`; `Component` composes through `SkeletonPoseLayout::ComposeGlobals`. Result is converted back to Local (parent-space, undoing the same composition) before being blended into the bone's local transform by `Alpha` — descendants are not touched directly, they ride along once `ComposeGlobals` runs downstream. All three modes `Ignore`, `alpha <= 0`, no `TargetSkeleton`, or `Bone` not found → returns the input pose unchanged. |
| `AnimationGraphVariableFactory::RegisterBuiltInTypes()` | Rejestruje wbudowane typy zmiennych (Integer/Float/Boolean/String/Vec3). Wołane raz z `Application::EngineInit()` — **Editor i Runtime dzielą tę samą fabrykę** (wcześniej robił to tylko edytor, więc Runtime miał pustą fabrykę i `AnimationGraphAssetLoader` gubił każdą zmienną przy wczytaniu grafu). |

**Podpięte do renderowania (2026-07-21):** `SkeletalMeshComponent` ma `PLU_PROPERTY() TUsePointer<AnimationGraph> AnimGraph` obok istniejącego `AnimationToShow` — **graf ma priorytet, gdy przypisany**, ale surowa animacja NIE jest kasowana ani ignorowana na stałe: odpięcie grafu (`AnimGraph = nullptr`) wraca od razu na `AnimationToShow`. Osobny licznik czasu `float GraphTimeSeconds` (runtime-only, jak `AnimationTimeTicks`) — graf nie ma jednego wspólnego FPS jak pojedyncza animacja, więc `AnimEvalContext::TimeSeconds` jedzie osobno; `OnUpdate` posuwa oba liczniki niezależnie, gdy `IsPlaying` (the instance derives its per-evaluation delta from `GraphTimeSeconds` inside `AnimationGraph::Evaluate`). `RenderSnapshotBuilder.cpp` (~linia 436, `"Skeletal Mesh Calculations"`): gałąź `if (animGraph) { ...AnimationGraph::Evaluate → lokalna poza → BoneLocalOverrides → SkeletonPoseLayout::ComposeGlobals... } else { /* stara pętla sample-and-compose dla AnimationToShow */ }`, obie kończą się w `layout.BuildBonePalette`. Cache pozy (`CachedPoseAnimUuid`/`CachedPoseTicks`) klucz teraz źródło-agnostyczny (`poseSourceUuid`/`poseTimeKey` = uuid+czas grafu **albo** animacji, którykolwiek aktywny) **plus** `CachedPoseGraphValueRevision` (patrz niżej — `SetFloat` przy zatrzymanym czasie nie zmieniałby nic innego w kluczu) **plus** `CachedPoseWorldMatrix` (`Matrix4`, compared against `worldComponent->GetWorldMatrix()`) — added for World-space graph nodes (`AnimTransformBoneNode`), which fold the component's world matrix into the local-space pose itself, so unlike everything else in this key the pose stops being independent of the component's transform. Costs 16 float comparisons per component per frame and a cache miss on every move even without a world-space node.

### AnimGraph — instancje per użytkownik (`PluEngine/Animation/AnimGraphVariableStore.h`, `AnimGraphInstance.h`)

Asset (`AnimationGraph::Variables`) trzyma tylko **definicje + wartości domyślne**. Żywe, per-komponentowe wartości (żeby dwie postacie z tym samym grafem mogły mieć różne `Speed`) żyją w `AnimGraphInstance`, jednej na `SkeletalMeshComponent`.

| Funkcja / typ | Opis |
|---|---|
| `TOwningPointer<IAnimationGraphVariable> IAnimationGraphVariable::Clone() const` | Głęboka kopia (Name/TypeName/PinTypeId + wartość) do świeżo skonstruowanej zmiennej tego samego konkretnego typu. Zaimplementowane raz w `AnimationGraphVariable<T>`. |
| `bool IAnimationGraphVariable::CopyValueTo(void* dst, const String& expectedPinTypeId) const` | Kopiuje wartość do `dst`, gdy `expectedPinTypeId == PinTypeId` (przez przypisanie `T`, nie `memcpy` — działa też dla `String`). Ścieżka odczytu data-pinów (`ReadDataPin`/`EvaluateDataOutput`). |
| `struct AnimGraphVariableStore` | Czysty magazyn wartości (nazwa → sklonowana zmienna), nic nie wie o nodach/grafie/assecie. `RebuildFrom(defaults)` (od zera), `MergeFrom(defaults)` (zachowuje wartości dla zmiennych o tej samej nazwie **i** `TypeName` — edycja listy zmiennych w PIE nie kasuje żywego stanu), `Find(name)`, `GetAll()` (cała lista, w kolejności), `template<T> bool Set(name, value)` / `template<T> bool TryGet(name, outValue)` (type-safe przez `dynamic_cast<AnimationGraphVariable<T>*>`), `GetValueRevision()` / `MarkValueChanged()` (bumpowana przez `Set`, `RebuildFrom`, `MergeFrom` gdy coś się realnie zmieniło; klucz cache'a pozy). |
| `struct AnimGraphInstance` (`PLU_STRUCT(PyExport)`) | Żywe wartości jednego "użytkownika" grafu. `BindTo(graph)` — (re)klonuje domyślne zmienne; tani no-op gdy uuid+`VariablesRevision` bez zmian, `MergeFrom` gdy ten sam graf zmienił listę zmiennych, `RebuildFrom` gdy graf się zmienił. `GetVariables()`, `GetGraph()`, `template<T> Set/TryGet` (C++). Python: `SetFloat/GetFloat`, `SetInt/GetInt`, `SetBool/GetBool`, `SetString/GetString`, `SetVec3/GetVec3`, `HasVariable(name)`, `GetVariableNames()`. `template<T> T& GetNodeState(UInt64 nodeUuid)` — per-node runtime state (`T : AnimNodeRuntimeState`, created lazily, dropped when the instance binds to a different graph; `ResetNodeStates()` clears it). `float LastEvalTimeSeconds` / `UInt64 EvaluationId` — bookkeeping `AnimationGraph::Evaluate` turns into `AnimEvalContext::DeltaSeconds` / `EvaluationId`. Editor-only: `String DebugName`, `static DynamicArray<AnimGraphInstance*>& GetLiveInstances(graphUuid)` (rejestr żywych instancji per asset, do panelu Variables w PIE). |
| `AnimGraphInstance* SkeletalMeshComponent::EnsureAnimGraphInstance()` | Tworzy przy pierwszym użyciu, woła `BindTo(AnimGraph)` (tanie gdy nic się nie zmieniło), `nullptr` gdy brak `AnimGraph`. Wołane co klatkę z `RenderSnapshotBuilder` (nie tylko podczas `IsPlaying`) i z `OnUpdate`. |
| `AnimGraphInstance* SkeletalMeshComponent::GetAnimGraphInstance()` (`PLU_FUNCTION(PyExport)`) | Alias Pythona dla `EnsureAnimGraphInstance()` — `comp.GetAnimGraphInstance().SetFloat("Speed", 5.0)`. |
| `UInt32 SkeletalMeshComponent::CachedPoseGraphValueRevision` | Dodatkowy klucz cache'a pozy obok mesh/anim/ticks: `AnimGraphInstance::GetVariables().GetValueRevision()` w momencie ostatniego builda. Bez tego `SetFloat` przy zatrzymanym czasie (`IsPlaying=false`) nie zmieniałby pozy (cache hit na reszcie klucza). |

Edytor (`AnimationGraphVariablesPanel`/`AnimationGraphViewport`/`AnimationGraphDetailsPanel`): każda mutacja listy zmiennych (Add/Delete/rename) bumpuje `AnimationGraph::VariablesRevision` (nie-serializowane, nie `PLU_PROPERTY`) obok `PanelChangedAsset()`. W PIE, gdy graf ma żywe instancje, Variables panel pokazuje combo `Defaults` + `DebugName` każdej instancji (`AnimationGraphViewport::SetInspectedInstance`/`GetInspectedInstance`); wybór zmienia, przeciw czemu rozwiązuje się `AnimationGraphViewport::GetSelectedVariable()` (nazwa → `store.Find` albo `graph->FindVariable`). Details panel w trybie live: Name/Type read-only, wartość edytowalna, **bez `PanelChangedAsset()`** (patrz `Editor/CLAUDE.md`, "Czego NIE brudzić") — zamiast tego `store.MarkValueChanged()`.

### BlendSpace — `PluEngine/AssetTypes/Animation/BlendSpace.h` (`namespace Plu`)

One asset type for 1D and 2D (`EBlendSpaceDimensions`): `AxisX`/`AxisY` (`BlendSpaceAxis`: `Name`, `Min`, `Max`, editor-only `GridDivisions`), `DynamicArray<BlendSample> Samples` (`AnimationAsset`, `Vec2 Position` in axis units, `ExcludeFromSync`), `TargetSkeleton`, editor-only `PreviewMesh`. Plain reflection (generic JSON); `BlendSpaceAssetLoader` only rebuilds the derived data after load and maps the type to `BlendSpaceViewport`.

| Function | Description |
|---|---|
| `void BlendSpace::RebuildTriangulation()` | Rebuilds the derived lookup data: 1D sort order, 2D Delaunay triangulation (in-house Bowyer–Watson over **axis-normalized** positions, so axes with different units weigh equally) + hull edges. **Call after every edit** of `Samples`, `Dimensions` or axis ranges, and after load. Bumps `GetRevision()`. |
| `void BlendSpace::ComputeWeights(Vec2 input, DynamicArray<BlendSampleWeight>& out) const` | Blend weights for an input point (axis units, clamped to the ranges): 1D = the two neighbours (lerp), 2D = barycentric weights of the enclosing triangle (≤ 3 samples). Outside the hull → projected onto the nearest hull edge; < 3 non-collinear samples → nearest segment/point. Weights > 0, sum 1; empty only for an empty space. |
| `Vec2 BlendSpace::ClampInput(Vec2) const` | Input clamped to the axis ranges (y = 0 in 1D). |
| `const DynamicArray<BlendSpaceTriangle>& BlendSpace::GetTriangles() const`, `UInt32 GetRevision() const` | Derived data for drawing / change detection. |

Editor-only drawing (`Editor/DefinedViewports/BlendSpace/BlendSpaceDrawing.h`): `BlendSpaceScreenMapping { Space, Min, Max }` (`ToScreen`/`FromScreen` between axis units and a screen rect; 1D on the centre line), `DrawBlendSpaceStructure(drawList, mapping, radius)` (triangulation/axis line + sample dots, colour-coded via `BlendSampleColor`), `DrawBlendSpaceThumbnail(space, w, h)` (read-only picture, used inside the graph node).

## Stringi (engine) — `PluEngine/PluUtils.h` (`namespace Plu`)

| Funkcja | Opis |
|---|---|
| `String MakeStringForDisplay(String text)` | Rozbija `CamelCase` na słowa rozdzielone spacją (z cache'em); do labeli w UI. |
| `String PrepareCodeForDistribution(String code)` | Usuwa komentarze i nadmiarowe whitespace z kodu (minifikacja przed dystrybucją). |

## Konwersje Jolt ↔ GLM — `PluEngine/Physics/PhysicsUtils.h` (`namespace Plu`)

`static` inline, do mostkowania matematyki Jolt Physics i glm:

| Funkcja | Opis |
|---|---|
| `JPH::RVec3 ToJPH(const Vec3&)` | `Vec3` → `JPH::RVec3`. |
| `Vec3 ToGLM(const JPH::RVec3&)` | `JPH::RVec3` → `Vec3`. |
| `JPH::Vec3 ToJPHVec3(const Vec3&)` | `Vec3` → `JPH::Vec3`. |
| `Vec3 ToGLMFromVec3(const JPH::Vec3&)` | `JPH::Vec3` → `Vec3`. |
| `JPH::Quat ToJPHRotation(Vec3 rotationDegrees)` | Engine Euler rotation in **degrees** → `JPH::Quat` (`sEulerAngles`). |
| `UInt32 GetUserData(const JPH::Body&, const JPH::SubShapeID&)` | Collider index of the hit sub-shape (compound sub-shape `mUserData`); index into `PhysicsWorld::mCollidersPerObject[objectUuid]`. A non-compound body has one collider → `0`. |

---

## Render utils — `PluEngine/Render/RenderUtils.h` (`namespace Plu`)

The OpenGL renderer is gone (shadows, culling, shader introspection, GL resource wrappers, the ImGui
render handoff); what is left here is API-agnostic. Camera constants: `kCameraNearClip = 0.1f`,
`kCameraFarClip = 100000.0f`.

| Function | Description |
|---|---|
| `DynamicArray<Vec3> GetFrustumCornersWorldSpace(const Matrix4& proj, const Matrix4& view)` | The 8 frustum corners in world space (allocates). |
| `void GetFrustumCornersWorldSpace(const Matrix4& proj, const Matrix4& view, Vec3 Out[8])` | Same without allocating — writes into the caller's array. |
| `void AppendConeWireframe(OutLineVerts, apex, dir, range, halfAngleRad, color, segments = 24, maxHalfAngleRad = π/2 - 0.01)` | Appends a cone wireframe (base circle + 4 spokes from the apex) to a line buffer, interleaved pos(3)+color(3) — the physics debug format. The rim lies on the **sphere** of radius `range`, not on a flat cap. The half-angle is clamped to `maxHalfAngleRad` (just under 90° by default, the spot light limit); pass up to `π` for cones wider than a hemisphere (particle launch cones). |
| `void AppendSphereWireframe(OutLineVerts, center, radius, color, segments = 32)` | Sphere wireframe as three axis-aligned great circles, same line format as `AppendConeWireframe`. Both are the low-level builders behind `DebugDrawAdapter::DrawDebugCone/DrawDebugSphere` — to draw into a scene, use the adapter (section Physics → Debug drawing), not these directly. |

### Render target previews — `GraphicsApiController`, `Editor/Utils/ImageViewNavigation.h`

Main thread only. Used by the **Render / GPU** panel (target list) and the **Texture Viewer**.

| Symbol | Description |
|---|---|
| `String RenderTargetInfo::Name` | Name shown in the editor; set it for every target you create. Empty gives `Render Target <id>`. |
| `DynamicArray<RenderTargetUIInfo> GetRenderTargetsInfo()` | Every live target: id, name, type, size, formats, allocated GPU memory. Unordered. |
| `ImTextureID GetImGuiTexture(PluUUIDType, RenderTargetChannel = RGB)` | Texture for `ImGui::Image`; `R` / `G` / `B` show one channel as grayscale. A depth-only target gives its depth. Ask every frame, never store the id: a resize replaces it. |
| `void DrawRenderTargetDepth(ImDrawList*, PluUUIDType, const Vec2& min, const Vec2& max, const Vec2& range)` | Adds the depth of a target to a draw list with `range.x..range.y` stretched to black..white (camera depth is nearly white without it). Works for `COLOR3D` and `DEPTH`. Uses the engine shader `EngineAssets/Shaders/DepthPreview.slang` (`SpecialShader::DepthPreview`): loaded on the first call, hot-reloadable. |
| `struct ImageViewNavigation` | Zoom and pan state for an image in a panel: `Update` (fit that follows the panel size), `ZoomAt` (keeps the point under the cursor), `PanBy`, `SetZoom`, `GetImageMin`. |

### Mesh bounding boxes — `PluEngine/AssetTypes/MeshBounds.h`, mesh components

| Symbol | Description |
|---|---|
| `BoundingBox CreateBoundingBoxForStaticMesh(StaticMesh*)` | Walks **every vertex** — never per frame, cache it (see `StaticMeshComponent::MeshBoundingBoxComputed` / `InstancedStaticMeshComponent`). |
| `BoundingBox CreateBoundingBoxForSkeletalMesh(SkeletalMesh*)` | Same for a skeletal mesh (bind pose). Cached in `SkeletalMeshComponent::MeshBoundingBox` + `MeshBoundingBoxComputed`. Animation pushes vertices outside these bounds — inflate the radius before culling with it. |
| `StaticMeshComponent::MeshBoundingBox` / `MeshBoundingBoxComputed` | Local-space bounding box of the component; `MeshBoundingBoxComputed` is the hard guard — computed once in `SetStaticMesh` when the mesh is already loaded (`StaticMesh::IsLoaded`, i.e. GPU-resident — nothing sets it until the Vulkan renderer uploads meshes). |
| `void StaticMeshComponent::SetMeshBoundingBox(const BoundingBox&)`, `void InstancedStaticMeshComponent::SetMeshBoundingBox(const BoundingBox&)` | The only supported way to change `MeshBoundingBox`: sets it, raises `MeshBoundingBoxComputed` and drops the cached world bounds derived from it. Assigning the field directly leaves those caches on the old box. |
| `void StaticMeshComponent::GetWorldBoundingSphere(Vec3& center, float& radius)` | World-space bounding sphere of the component (local box through the world transform), cached against `GetTransformVersion()` — a component that did not move answers from memory. |
| `const DynamicArray<InstanceBoundingSphere>* InstancedStaticMeshComponent::GetInstanceWorldBounds()` | Per-instance world spheres, parallel (same index) to `GetInstanceWorldMatrices()` / `GetInstanceNormalMatrices()` and built in the same cache rebuild. |

### Engine asset constants — `ReflectionCache/EngineAssets.h`

`Plu::EngineAssets::*` (one `UInt64` UUID per `.pluasset` under `EngineAssets/`) is refreshed by the
**build**: `EngineAssetsIndexer.py` hangs on the `EngineAssetsIndex` target, which `Engine` depends on, so
it runs **before** compilation and only when a `.pluasset` or the script itself changes. No manual run.

**When adding similar generators:** make it a separate **target**, not `add_custom_command(TARGET ...
PRE_BUILD)`. `PRE_BUILD` is honoured only by the Visual Studio generator; Ninja/Makefiles degrade it to
`PRE_LINK`, i.e. it runs **after** the compilation that needs the generated header. The reflection
generator gets away with it only thanks to its extra `execute_process` bootstrap at configure time.

### Okna — `PluEngine/Window/WindowsManager.h`, `PluEngine/Window/Window.h`

Wszystkie okna silnika należą do `WindowsManager` (`ApplicationInfo::AppWindowsManager`). Okno 0 to
okno główne: manager je zna, ale nigdy nie niszczy — jego zamknięcie kończy `Application::Run`.

| Symbol | Opis |
|---|---|
| `TUsePointer<IWindow> WindowsManager::RequestNewWindow(const WindowProperties&)` | Tworzy obiekt okna od razu (id i wskaźnik są od razu użyteczne), ale okno OS powstaje dopiero w `ProcessPendingWindows()` na początku następnej klatki. |
| `void WindowsManager::RequestCloseWindow(UInt32)` / `bool IsWindowClosing(UInt32)` | Odroczone zamknięcie: okno natychmiast przestaje dostawać klatki, niszczone jest w `ProcessClosingWindows()` po potwierdzeniu render threadu. Okno 0 jest ignorowane. |
| `TUsePointer<IWindow> WindowsManager::GetWindow(UInt32)` / `GetMainWindow()` / `GetWindows()` / `GetWindowsAmount()` | Wyszukiwanie po id silnika (również wśród okien dopiero zamówionych). |
| `bool WindowsManager::IsAnyWindowFocused()` | Whether any engine window has focus. Passed to `InputManager::Update()` every frame: without focus everything held is released and the game gets no input. |
| `bool WindowsManager::AreAllWindowsMinimized()` | True when there is at least one window and all of them are minimized. `Application::Run` then waits for a platform event (at most 0.1 s) instead of spinning: minimized windows are not acquired or rendered by the Vulkan controller, so nothing else paces the loop. |
| `UInt32 IWindow::GetWindowID()` | **Id silnika** (monotoniczny licznik z `PlutexCreateWindow`), nie id platformy. Okno główne = 0. Id SDL: `SDLWindow::GetSDLWindowID()`. |
| `IVec2 IWindow::GetWindowPosition()` / `SetWindowPosition(IVec2)` | Pozycja lewego górnego rogu na pulpicie — do zapisu układu okien. |
| `WindowProperties::Position` / `Resizable` / `InitImGui` | Pozycja (`{-1,-1}` = wyśrodkuj), czy okno da się skalować, czy `WindowsManager` ma mu stworzyć kontekst ImGui. |

### Platform — `PluEngine/Platform/Platform.h`

Everything OS-specific that is not a single window lives in `IPlatform` (`ApplicationInfo::AppPlatform`), not in static methods of the window classes. One instance, created in `Application::EngineInit` with `IPlatform::PlutexCreatePlatform` (same scheme as `PlutexCreateWindow`: `SDLPlatform` on Linux, `WindowsPlatform` on Windows) and initialised before any window exists. Main thread only, except `WakeEventLoop`.

| Symbol | Description |
|---|---|
| `void IPlatform::Init()` / `Shutdown()` | Bring the OS layer up / down (`SDL_Init` / `SDL_Quit` on Linux). `Shutdown` runs after `WindowsManager::Shutdown`. |
| `void IPlatform::PollEvents()` | Drains the OS event queue once per frame and routes each event to its window (SDL: by SDL window id, `SDLPlatform::RegisterWindow`; WinAPI: `DispatchMessage` → `WindowProc`). |
| `void IPlatform::WaitForEvents(float)` / `WakeEventLoop()` | Power saving: block the main thread until an event arrives or the timeout runs out / break that wait from any thread. |
| `void IPlatform::SpawnConsoleWindow()` | Windows: allocates a console and adds a colour sink to both loggers. No-op on Linux. |
| `DynamicArray<const char*> IPlatform::GetRequiredVulkanInstanceExtensions()` | Instance extensions the platform's surfaces need (SDL: `SDL_Vulkan_GetInstanceExtensions`; Windows: `VK_KHR_surface` + `VK_KHR_win32_surface`). |
| `bool IPlatform::GetVulkanPresentationSupport(VkInstance, VkPhysicalDevice, UInt32 queueFamilyIndex)` | Whether a queue family can present to the platform's windows, without a surface (SDL: `SDL_Vulkan_GetPresentationSupport`; Windows: `vkGetPhysicalDeviceWin32PresentationSupportKHR` looked up in `vulkan-1.dll`). `Platform.h` declares `VkInstance` / `VkPhysicalDevice` itself, so the platform layer needs no Vulkan headers. |

### Vulkan validation settings — `PluEngine/Vulkan/VulkanValidationSettings.h`

`VulkanValidationSettings` is a reflected `PLU_STRUCT` read from `VulkanValidationSettings.json` next to the executable when `VulkanGraphicsController::CreateInstance` runs; a missing file is written with the defaults. Changes apply on the next start. Validation messages (warnings and errors, from `VK_EXT_debug_utils`) go to `PLU_CORE_WARN` / `PLU_CORE_ERROR` as `VkDebug [Type] MessageId: text`.

| Symbol | Description |
|---|---|
| `bool EnableValidation` | Enables `VK_LAYER_KHRONOS_validation` (when installed) and the debug messenger. Default: on in Debug (`PLU_DEBUG`), off otherwise. |
| `bool SynchronizationValidation` | `VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT` (hazards come as `SYNC-HAZARD-*`). Default on. |
| `bool BestPractices` | `VK_VALIDATION_FEATURE_ENABLE_BEST_PRACTICES_EXT`. Default off — noisy. |
| `bool BreakOnError` | `PLU_DEBUGBREAK()` inside the callback on every validation error, so the debugger stops at the offending call. Default off. |
| `static VulkanValidationSettings Load()` / `bool Save() const` / `static PathW GetJSONPath()` | Read (or create) / write the JSON file. |

### Vulkan one-time commands and queue access — `PluEngine/Vulkan/Utils/SingleTimCommands.h`

`VkQueue` and `VkCommandPool` need external synchronization. Every use of `PluVkContext::GraphicsQueue` (submit, present, `vkQueueWaitIdle`, `vkDeviceWaitIdle`, anything ImGui's Vulkan backend submits) goes under `PluVkContext::QueueMutex`; `PluVkContext::CommandPool` holds only the main thread's frame command buffers. See `MULTITHREADING.md`, "Vulkan queue and command pools".

| Symbol | Description |
|---|---|
| `VkCommandBuffer BeginSingleTimeCommands(PluVkContext*)` | Allocates and begins a one-time-submit command buffer from the calling thread's own command pool (created lazily on first use, like the Slang sessions in `ShaderManager.cpp`). Any thread. |
| `void EndSingleTimeCommands(PluVkContext*, VkCommandBuffer)` | Ends it, submits under `QueueMutex` with the thread's fence, waits on that fence outside the lock (not on the whole queue) and frees the buffer. Must run on the thread that called `Begin`. |
| `void WaitDeviceIdle(PluVkContext*)` | `vkDeviceWaitIdle` under `QueueMutex`. Use it instead of calling `vkDeviceWaitIdle` directly. |
| `void DestroyThreadCommandPools(PluVkContext*)` | Destroys every per-thread pool and fence and bumps `ThreadCommandPoolsGeneration`, so a thread that submits again builds a new pool. Called from `VulkanGraphicsController::Shutdown`, after the device is idle; no thread may be inside `Begin`/`End` at that moment. |

---

## DynamicArray (PluSTL) — `PluSTL/Array/Array.h`

Poza podstawami (`PushBack`/`EmplaceBack`/`Reserve`/`Sort`/`Append`/`Find`/`Contains`/`IndexOf`) tablica ma zestaw utilsów. `InvalidIndex` = `static_cast<SizeType>(-1)` — wartość zwracana przez `IndexOf*` i `GetRandomIndex()` przy braku wyniku.

Built from a brace list (`DynamicArray<int> a = {1, 2, 3};`) and assigned from one: `a = {4, 5};` replaces the contents and keeps the storage when the list fits, so no reallocation. `a = {}` empties it.

**Usuwanie** — jedna rodzina `Remove*`, wspólna z `HashMap`/`HashSet`/`Queue`:

| Funkcja | Opis |
|---|---|
| `bool Remove(const T&)` | Usuwa pierwszy równy element; `false` gdy nie znaleziono. |
| `template SizeType RemoveIf(Predicate)` | Usuwa wszystkie pasujące; zwraca ile. |
| `void RemoveAt(SizeType index)` | Usuwa po indeksie. **Rzuca `std::out_of_range`** przy złym indeksie. |
| `void RemoveAt(Iterator)` | Usuwa pod iteratorem; iterator poza zakresem = no-op. |
| `void RemoveRange(Iterator first, Iterator last)` | Usuwa półotwarty zakres `[first, last)`. |
| `void PopBack()` | Zdejmuje ostatni; no-op na pustej tablicy. |

`Erase(Iterator)` i `Erase(Iterator, Iterator)` zostały jako `[[deprecated]]` aliasy do `RemoveAt`/`RemoveRange` — nic w silniku ich nie używa, znikną.

**Losowanie** (silnik z `PluRandom`, patrz niżej):

| Funkcja | Opis |
|---|---|
| `SizeType GetRandomIndex() const` | Losowy indeks; `InvalidIndex` gdy pusto. |
| `T& GetRandomItem()` / `const T&` | Losowy element. **Rzuca `std::out_of_range` na pustej tablicy.** |
| `T* GetRandomItemPtr()` / `const T*` | Jak wyżej, ale `nullptr` zamiast wyjątku. |
| `template T* GetRandomItemIf(Predicate)` | Losowy element spełniający predykat (reservoir sampling — jeden przebieg, zero alokacji); `nullptr` gdy nic nie pasuje. |
| `void Shuffle()` | Tasowanie Fisher-Yates in-place. |

**Szybkie usuwanie** (O(1), **nie zachowuje kolejności** — w odróżnieniu od `RemoveAt`/`Remove`, które przesuwają ogon):

| Funkcja | Opis |
|---|---|
| `void RemoveAtSwap(SizeType index)` | Podmienia z ostatnim i skraca. Rzuca przy złym indeksie. |
| `bool RemoveSwap(const T& value)` | To samo po wartości; `false` gdy nie znaleziono. |

**Zapytania:**

| Funkcja | Opis |
|---|---|
| `bool IsValidIndex(SizeType) const` | Indeks w zakresie. |
| `template SizeType IndexOfIf(Predicate) const` | Indeks pierwszego pasującego; `InvalidIndex` gdy brak. |
| `template bool ContainsIf(Predicate) const` / `Any(Predicate)` | Czy istnieje pasujący element (aliasy). |
| `template bool All(Predicate) const` | Czy wszystkie pasują (pusta tablica → `true`). |
| `template SizeType CountIf(Predicate) const` | Ile pasuje. |
| `SizeType Count(const T&) const` | Ile równych wartości. |
| `Iterator MinElement(Comparator = <)` / `MaxElement(...)` | Iterator do min/max wg komparatora "mniejszości"; `End()` gdy pusto. |
| `template<typename R = T> R Sum() const` | Suma elementów; `R` chroni przed przepełnieniem (np. `Sum<UInt64>()`). |

**Modyfikacja:**

| Funkcja | Opis |
|---|---|
| `bool AddUnique(const T&)` | `PushBack` tylko gdy elementu nie ma; `true` = dodano. |
| `void SwapItems(SizeType a, SizeType b)` | Zamiana dwóch elementów (no-op przy złych indeksach). |
| `void Swap(DynamicArray&)` | Zamiana zawartości dwóch tablic (O(1), zamienia też alokatory). |
| `void Fill(const T&)` | Nadpisuje wszystkie istniejące elementy; **nie zmienia rozmiaru** (najpierw `Resize`). |
| `template void ForEach(Func)` (+ `const`) | Calls `func(item)` for every element, front to back; takes `T&` (may modify in place), `const T&` on a const array. No index argument, unlike `ConcurrentArray::ForEach`. Do not add or remove elements from inside `func`. |

**Transformacje** (zwracają nową tablicę, nie modyfikują źródła):

| Funkcja | Opis |
|---|---|
| `template DynamicArray Filter(Predicate) const` | Kopia elementów spełniających predykat. |
| `template auto Map(Func) const` | Mapowanie 1:1; typ wyniku wyprowadzany z funkcji (`DynamicArray<decltype(func(item))>`). |
| `template<typename R> R Reduce(R init, Func) const` | Składanie do jednej wartości od początku: `acc = func(acc, item)`. Typ akumulatora z `init` (np. `Reduce(String(), ...)` scala stringi). |
| `DynamicArray Slice(SizeType start, SizeType count = InvalidIndex) const` | Kopia podzakresu; wyjście poza koniec jest przycinane, nie rzuca. Domyślnie do końca. |
| `DynamicArray First(SizeType count) const` / `Last(SizeType count) const` | Kopia n pierwszych / ostatnich elementów; `count` większe od rozmiaru = cała tablica (**nie** rzuca). Nie mylić z `Front()`/`Back()`, które zwracają referencję do jednego elementu. |

`operator==` / `operator!=` porównują rozmiar i elementy po kolei.

### Random — `PluSTL/Random/Random.h` (`namespace PluRandom`)

Header-only `std::mt19937_64` **thread_local** — losowanie z każdego wątku jest bezpieczne, ale sekwencje nie są współdzielone (a `Seed()` dotyczy tylko bieżącego wątku).

| Funkcja | Opis |
|---|---|
| `void Seed(uint64_t)` | Ziarno silnika bieżącego wątku — deterministyczne losowanie (testy, replay). |
| `uint64_t NextUInt64()` | Surowa liczba z silnika. |
| `size_t NextIndex(size_t size)` | Indeks z `[0, size)`; dla `size == 0` zwraca 0. |
| `int64_t NextInt(min, max)` | Liczba z `[min, max]` **obustronnie domkniętego**; odwrócone limity normalizowane. |
| `float NextFloat(min = 0, max = 1)` | Liczba z `[min, max)`. |
| `bool NextBool(probability = 0.5f)` | Rzut monetą z zadanym prawdopodobieństwem sukcesu. |

**`PluRandom::FastRandom`** — xoshiro128+ for hot loops (particle spawning), a value type with its own state: own one per object/thread, it is not thread-safe and never touches the thread_local engine. No distribution object and no TLS lookup per draw, which is what makes `NextFloat` above slow in a tight loop (and very slow in Debug).

| Member | Description |
|---|---|
| `FastRandom()` / `explicit FastRandom(uint64_t seed)` / `void Seed(uint64_t)` | Default-constructed instances are seeded from the thread's engine (`NextUInt64`), so they never share a sequence. Seeds go through splitmix64 — any value, 0 included, is valid. |
| `uint32_t NextUInt32()` | Raw draw. The low bits of xoshiro128+ are weak — shift down rather than mask. |
| `float NextFloat()` / `float NextFloat(min, max)` | `[0, 1)` from the top 24 bits / `[min, max)`. Bounds are **not** normalized — pass `min <= max`. |

Do losowych transformów w edytorze (z jawnym seedem i wsadowym wypełnianiem tablic) jest osobne `Editor/Utils/RandomTransformUtils.h` — patrz sekcja Editor.

---

## HashMap (PluSTL) — `PluSTL/HashMap/HashMap.h` (`namespace Plu`)

`HashMap<TKey, TValue, THasher = DefaultHash<TKey>, TAllocator = DefaultAllocator<std::pair<TKey,TValue>>>`
replaces `std::unordered_map`. `GameHashMap` is a transitional alias for the same type — the
name is being retired, write `HashMap` in new code.

**Separate chaining, on purpose.** `Find` and `operator[]` hand back a `TValue*` and callers
across the engine hold on to it, so a node has to keep its address: a rehash only relinks
`Next` pointers, it never moves a node. Open addressing would be more cache-friendly but would
invalidate every outstanding pointer on growth.

**The per-insert malloc is gone.** Removed and cleared nodes go onto a free list and get
reused, so a map that is `Clear()`ed and refilled every frame — `RenderSnapshotBuilder`'s batch
lookup and frame-use counters — allocates during the first frames and then never again. Call
`ShrinkToFit()` to hand that pooled storage back.

Bucket count is always a power of two, so the bucket index is a mask rather than a division.

| Funkcja | Opis |
|---|---|
| `HashMap(std::initializer_list<std::pair<TKey, TValue>>)` | `HashMap<int, String> m = {{1, "one"}, {2, "two"}};` Reserves up front; a repeated key keeps its **first** value, as `Insert` does. `m = {{…}}` replaces the contents and reuses the buckets and pooled nodes. |
| `bool Insert(const TKey&, const TValue&)` / `(TKey&&, TValue&&)` | `false` when the key already exists — the existing value is **not** overwritten. |
| `bool InsertOrAssign(const TKey&, const TValue&)` / `(…, TValue&&)` | Always writes. `true` = the key was new, `false` = an existing value was replaced. |
| `template bool Emplace(const TKey&, Args&&...)` | Builds the value in place. Like `Insert`, does nothing when the key exists. |
| `TValue* Find(const TKey&)` / `const TValue* Find(…) const` | `nullptr` on a miss. The pointer stays valid until **that key** is removed — inserts and rehashes do not invalidate it. |
| `bool Contains(const TKey&) const` | |
| `TValue& operator[](const TKey&)` | Inserts a value-initialized `TValue` when the key is absent. Requires `TValue` to be default-constructible. |
| `bool Remove(const TKey&)` | `false` when the key was not there. The node's storage goes to the free list. |
| `void Clear()` | Destroys every element but keeps buckets **and** node storage, so refilling costs no allocations. |
| `void ShrinkToFit()` | Releases the pooled node storage. |
| `SizeType Size()` / `bool IsEmpty()` | |
| `SizeType BucketCount()` / `SizeType Capacity()` / `float LoadFactor()` | `Capacity()` = elements that fit before the next rehash. `static constexpr float MaxLoadFactor()` = 0.75. |
| `void Reserve(SizeType count)` | Sizes the map so `count` elements fit without rehashing. |
| `void Rehash(SizeType bucketCount)` | Rounded up to a power of two, never below what the current elements need. |
| `void Swap(HashMap&)` | |
| `Iterator Begin()/End()` + `begin()/end()/cbegin()/cend()` (+ `const`) | Forward iteration over `std::pair<TKey, TValue>`, bucket by bucket. Order is unspecified and changes on rehash. |

Copyable and movable. A moved-from map is empty but fully usable — it re-allocates its buckets
on the next insert rather than dividing by a zero bucket count.

---

## HashSet (PluSTL) — `PluSTL/HashSet/HashSet.h` (`namespace Plu`)

`HashSet<T, Hasher = DefaultHash<T>, Allocator = DefaultAllocator<T>>` replaces
`std::unordered_set`. **Open addressing** with linear probing and tombstones — unlike `HashMap`,
elements live inside one contiguous slot table, so `Find` returns an iterator and **any insert
that rehashes invalidates it**. Copy the value out rather than holding the iterator.

Capacity is a power of two; max load factor 0.75. `Remove` leaves a tombstone and triggers a
rehash once tombstones pass half the capacity.

| Funkcja | Opis |
|---|---|
| `HashSet(std::initializer_list<T>)` | `HashSet<String> s = {"a", "b"};` Reserves up front; duplicates collapse. Braces now pick this over `explicit HashSet(std::size_t)`: `HashSet<int> s{64}` is a set holding 64 — write `HashSet<int> s(64)` for a capacity. `s = {…}` replaces the contents and keeps the slot table. |
| `bool Insert(const T&)` / `(T&&)` | `false` when the element is already there. |
| `template bool Emplace(Args&&...)` | Builds the element from the arguments and inserts it. Unlike a map's `Emplace` this cannot skip the construction — a set probes by the value itself — so it saves a named temporary, not the work. |
| `bool Remove(const T&)` | |
| `Iterator Find(const T&)` / `ConstIterator Find(…) const` | `End()` on a miss. |
| `bool Contains(const T&) const` | |
| `void Clear()` | Keeps the slot table. |
| `SizeType Size()` / `Capacity()` / `bool IsEmpty()` / `float LoadFactor()` | |
| `void Reserve(SizeType)` / `void Rehash(SizeType)` | Both round up to a power of two. |
| `Iterator Begin()/End()` + `begin()/end()/cbegin()/cend()` (+ `const`) | |

---

## Allocators (PluSTL) — `PluSTL/Allocators/Default.h` (`namespace Plu`)

The interface every PluSTL container expects:

```cpp
using ValueType = T;
template<typename U> using Rebind = <this allocator, for U>;   // optional
T*   Allocate(std::size_t count) noexcept;                     // nullptr on failure
void Deallocate(T* ptr, std::size_t count) noexcept;
void Construct(T* ptr, Args&&... args);
void Destroy(T* ptr) noexcept;
```

`Allocate` is **failable, not throwing** — it returns `nullptr` and the containers drop the
operation rather than write past the end (`DynamicArray::PushBack` and `Queue::PushBack` become
no-ops; `EmplaceBack`, which owes the caller a reference, aborts).

| Element | Opis |
|---|---|
| `DefaultAllocator<T>` | Global new/delete, plus two things the raw operators do not give you: an over-aligned `T` (anything past `__STDCPP_DEFAULT_NEW_ALIGNMENT__`, e.g. `alignas(64)`) gets a correctly aligned block, and a `count * sizeof(T)` overflow returns `nullptr` instead of wrapping into a small request. Stateless. |
| `RebindAllocatorT<Allocator, U>` | `Allocator` re-targeted at `U`. Containers that need storage for something other than `T` (`HashMap`'s nodes and bucket heads, `HashSet`'s slots) go through this, so a caller-supplied allocator is actually used. An allocator with no `Rebind` alias falls back to `DefaultAllocator<U>`. |

`DefaultAllocator` is exported back into the global namespace by a `using` declaration, so both
`DefaultAllocator<T>` and `Plu::DefaultAllocator<T>` compile.

---

## Hashers (PluSTL) — `PluSTL/Hashers/Default.h`, `Hashers/String.h`, `Hashers/Pointers.h` (`namespace Plu`)

`DefaultHash<T>` is the default `THasher` for `HashMap`, `HashSet` and their concurrent
counterparts. It handles directly:

| Rodzaj klucza | Jak liczy |
|---|---|
| dowolny typ całkowity (`UInt8`…`UInt64`, `char`, `bool`, `long long`, …) | MurmurHash3 finalizer for ≤ 4 bytes, splitmix64 above — routed by width, so every integer type avalanches. |
| enumy | Through the underlying integral type. |
| `float` / `double` | Bits, **after canonicalizing**: `-0.0` hashes as `+0.0` (they compare equal) and every NaN hashes alike. |
| `T*` | The address. |
| `TUsePointer<T>` | The address of the control block, not of the object — `Hashers/Pointers.h`, pulled in by `TUsePointer.h`. Never throws and stays the same after the object dies, so an expired key keeps its bucket; copies and `Derived`/`Base` views of one object hash alike. `TUsePointer::operator==` compares the same thing, so lookups never throw either. |
| `std::pair<A, B>` | `DefaultHash<A>` of `first`, then `HashCombine` with `DefaultHash<B>` of `second` — both members need a `DefaultHash`, nests (`pair<String, EngineObjectHandle>`, `pair<pair<…>, …>`). Order matters. Without it a pair key would not compile: `std::pair` is never trivially copyable. |
| `Vec2/3/4`, `IVec2/3/4`, `UVec2/3/4`, `Quaternion`, `Matrix4` (any `glm::vec` / `glm::qua` / `glm::mat`) | Component by component through `DefaultHash<T>` + `HashCombine` — `PluBase/GlmHash.h`, pulled in by `PluBase/Types.h` (and so by `PluTypes.h`). Order matters, so `(1,2,3)` and `(3,2,1)` differ. |
| `String` / `StringW` (`BasicString`), `Path` / `PathW` (`BasicPath`) | FNV-1a over the characters, so two equal strings hash equally regardless of SSO vs heap. |
| `const char*` / `char*` / `const wchar_t*` / `wchar_t*` | The text, not the pointer. `nullptr` → 0. |
| anything else | **Falls back to hashing the object's raw bytes.** |

**Uwaga o fallbacku.** The byte-wise path reads `sizeof(T)` bytes, **padding included**. For a
struct with holes — e.g. `{ UInt32; UInt32; bool; }`, nine bytes in a twelve-byte struct — two
objects that compare equal can hash differently, because the padding is whatever was on the
stack. Write a specialization for such a key:

```cpp
template<> struct Plu::DefaultHash<MyKey> {
    std::size_t operator()(const MyKey& k) const noexcept {
        std::size_t h = DefaultHash<UInt32>{}(k.A);
        HashCombine(h, DefaultHash<UInt32>{}(k.B));
        return h;
    }
};
```

`HashCombine(std::size_t& seed, std::size_t value)` never collapses when either side is 0 —
which a plain xor or multiply does. (That was a real bug: `DefaultHash<EngineObjectHandle>`
ended in `hash *= failHash`, and the MurmurHash3 finalizer of 0 is 0, so **every valid handle
hashed to 0** and landed in one bucket.)

A key type that is not trivially copyable is a **compile error**, not a silent wrong answer:
the fallback would hash a pointer instead of the pointed-to value. Such a type states how it
hashes.

`Detail::HashBytes(ptr, length, seed)` is the single FNV-1a implementation behind all of the
byte-wise hashers.

**Why the glm specializations exist.** `Vec3` is three floats — trivially copyable, no padding
— so the byte-wise fallback compiles and is wrong in exactly one way: it hashes the float
*bits* while `operator==` compares the float *values*, and the two disagree on `-0.0f`. A cache
keyed by a vector could therefore hold two entries under keys that compare equal.
`PhysicsWorld` keys its scaled-shape cache by `GetWorldScale()`, which is scene data.

What hashing still cannot fix: a **NaN** component makes `operator==` false against itself, so
a NaN key never matches on lookup however it is hashed, and `operator[]` would insert a fresh
entry every call. Keep NaN out of keys. (The bounding-box path is safe — `CreateBoundingBox`
starts at zero and only widens, and the extents are clamped to `[0.001, FLT_MAX]`.)

> `String/String.h`, `Path/Path.h` and `PluTypes.h` include their own hash specializations, so
> any translation unit that can name the type can also key a `HashMap` with it — not only the
> ones that go through the `PluSTL_FWD.h` precompiled header. Follow that rule for new key
> types: the hasher travels with the type.

---

## Queue (PluSTL) — `PluSTL/Queue/Queue.h` (`namespace Plu`)

`Queue<T>` is a FIFO over a ring buffer — what `DynamicArray` cannot do cheaply, since popping its
front shifts every remaining element down. Here push and pop are both O(1) and the storage is reused
as the queue walks around it. Included by `PluSTL_FWD.h` (no threading headers), so it is available
everywhere. The guarded version is `ConcurrentQueue` — same API plus `Drain`.

The API is `DynamicArray`'s wherever the operation exists on both, so moving a member from one to
the other is a type change. The difference is **which end you take from**: `PopFront`, not
`PopBack`. Indices and iterators are **logical** — index 0 is the front, whatever the buffer is
doing underneath.

| Function | Description |
|---|---|
| `void PushBack(const T&)` / `(T&&)` / `template T& EmplaceBack(Args&&...)` | Append at the back. Growth doubles (first allocation 4). |
| `void PopFront()` | Drops the front element; a **no-op** on an empty queue, like `DynamicArray::PopBack`. |
| `bool TryPopFront(T& out)` | Moves the front element into `out` and drops it; `false` when empty (`out` untouched). The "take one item of work" loop: `T item; while (q.TryPopFront(item)) Process(item);` |
| `T& Front()` / `T& Back()` (+ `const`) | Ends of the queue. UB when empty, as on `DynamicArray`. |
| `T& operator[](SizeType)` (+ `const`) / `T& At(SizeType)` (+ `const`) | Logical index, 0 = front. `At` throws `std::out_of_range`. |
| `SizeType Size()` / `SizeType Capacity()` / `bool IsEmpty()` | Capacity is exact — no power-of-two rounding; the wrap is one conditional subtract, not a modulo. |
| `void Reserve(SizeType)` / `void ShrinkToFit()` / `void Clear()` | `Reserve` grows only. Both reallocations unwrap the ring (front lands at physical 0). |
| `void Swap(Queue&)` | O(1) — what makes `ConcurrentQueue::Drain` a constant-time handover. |
| `Iterator Begin()/End()` + `begin()/end()` (+ `const`) | Front-first iteration, so range-for works. Not raw pointers (elements wrap) but a small class over "queue + logical index"; `it - Begin()` still gives the index. Any push may invalidate them, as on `DynamicArray`. |
| `Iterator Find(const T&)` / `template Iterator FindIf(Pred)` (+ `const`) | `End()` on a miss. |
| `bool Contains(const T&)` / `SizeType IndexOf(const T&)` | `IndexOf` returns `InvalidIndex` (`== SizeType(-1)`) on a miss. |

Copy/move construction and assignment, `std::initializer_list` construction and assignment and a
custom allocator all work as on `DynamicArray`. There is no `PushFront`/`PopBack` — it is a queue, not a deque.

---

## String (PluSTL) — `PluSTL/String/String.h`

Statyczne helpery na `BasicString` (`String` / `StringW`). Dostępne jako `String::Nazwa(...)`.

**Konwersje liczbowe → String:**

| Funkcja | Opis |
|---|---|
| `String::FromInt<IntT>(value)` | Liczba całkowita → String. |
| `String::FromFloat<FloatT>(value, int precision = 6)` | Liczba zmiennoprzecinkowa → String. |
| `String::FromBool(bool)` | `"true"` / `"false"`. |
| `String::FromPointer<T>(T* ptr)` | Wskaźnik → String (hex). |

**Parsowanie String → liczba:**

| Funkcja | Opis |
|---|---|
| `str.ToInt<IntT>(bool* success = nullptr)` | String → liczba całkowita. |
| `str.ToDouble(bool* success = nullptr)` | String → `double`. |
| `str.ToFloat(bool* success = nullptr)` | String → `float`. |

**Konwersje szerokość znaku** (pełne UTF-8 ↔ UTF-16/32; narrow = UTF-8, wide = UTF-16 na Windows / UTF-32 na Linux, nieprawidłowe sekwencje → U+FFFD):

| Funkcja | Opis |
|---|---|
| `String::FromNarrow(const char*)` / `FromNarrow(String)` | `char*` (UTF-8) → bieżący typ stringa. |
| `String::FromWide(const wchar_t*)` / `FromWide(StringW)` | `wchar_t*` → bieżący typ stringa. |
| `str.ToWide()` | Bieżący string → `StringW`. |
| `str.ToNarrow()` | Bieżący string → `String` (UTF-8). |
| `Plu::StringEncoding::{DecodeUtf8, EncodeUtf8, DecodeWide, EncodeWide, Utf8EncodedLength, WideEncodedLength}` | Niskopoziomowe helpery kodowania per-codepoint (`String/String.h`). |

**Formatowanie** (placeholdery `{}` lub indeksowane `{0}`):

| Funkcja | Opis |
|---|---|
| `String::Format(fmt, args...)` | Statyczna metoda formatująca. |
| `Plu::Format(const char*/String fmt, args...)` | Wolna funkcja, zwraca `String`. |
| `Plu::FormatW(const wchar_t*/StringW fmt, args...)` | Wolna funkcja, zwraca `StringW`. |

**Strip** (Python-style; `chars == nullptr` strips whitespace — space, `\t`, `\n`, `\r`; otherwise strips any character found in `chars`):

| Function | Description |
|---|---|
| `str.Strip(const CharT* chars = nullptr)` | Returns a copy with leading and trailing `chars` removed. |
| `str.StripLeft(chars)` / `str.StripRight(chars)` | Returns a copy stripped on one side only. |
| `str.StripInPlace(chars)` / `StripLeftInPlace(chars)` / `StripRightInPlace(chars)` | Same, modifying the string in place. |

---

## Path / FSUtils (PluSTL) — `PluSTL/Path/Path.h`, `PluSTL/Path/FSUtils.h` (`namespace Plu`, `Plu::FSUtils`)

Both are purely lexical: they never touch the disk, so symlinks are not followed and nothing has to exist.

| Function | Description |
|---|---|
| `path.GetNormalized()` | Drops `.` components, redundant and trailing separators, and folds `name/..`. A leading `..` stays on a relative path (`a/../../b` → `../b`) and is dropped at the root of an absolute one (`/../a` → `/a`). A path that folds away entirely gives `.`; an empty path stays empty. |
| `FSUtils::ResolvePath(path, baseDirectory)` | `path` made relative to `baseDirectory`, normalized. An absolute `path` (or one with a drive on Windows) ignores the base. `baseDirectory` is a directory — to resolve against a file's location pass `file.GetParentPath()`. Template over `BasicPath`, so `Path` and `PathW` both work (both arguments the same type). Example: `.slang` paths stored in a shader descriptor relative to the `.pluasset` (`ShaderManager::LoadShader`). |

---

## Concurrent containers (PluSTL) — `PluSTL/Concurrent/`

Purpose-built containers for data touched by more than one thread. Header-only, `namespace Plu`.
**Not** pulled in by `PluSTL_FWD.h` (it is the PCH for the whole project) — include the one header
you need, e.g. `#include "PluSTL/Concurrent/ConcurrentHashMap.h"`, or `PluSTL/Concurrent/Concurrent.h` for all of
them (it also carries the canonical write-up of the rules below).

**The API is the single-threaded one.** Each container mirrors its PluSTL counterpart name for
name, so switching a member over is a type change and not a rewrite:

| Concurrent | Mirrors |
|---|---|
| `ConcurrentHashMap` | `HashMap` |
| `ConcurrentHashSet` | `HashSet` |
| `ConcurrentArray` | `DynamicArray` |
| `ConcurrentQueue` | `Queue` (and is one, behind a mutex) |
| `ConcurrentRingQueue` | `Queue`, minus what a bounded lock-free ring cannot promise (`TryPushBack` can fail) |
| `ConcurrentString` | `String` |

`Insert` / `Emplace` / `Contains` / `Remove` / `Clear` / `Size` / `IsEmpty` / `Capacity` /
`Reserve` / `Rehash` / `IndexOf` / `LoadFactor` mean exactly what they mean on the single-threaded
type. Where a member is missing, one of the rules below says why and the header names the
replacement.

Three rules apply to every type here:

1. **Nothing hands out a pointer, reference or iterator into the storage.** Reads copy out
   (`Find`/`Get`/`Snapshot`), in-place mutation goes through a visitor that runs while the relevant
   lock is held. Under a lock, a raw handle is a dangling-reference generator the moment another
   thread rehashes or removes the node — which is exactly why `DynamicArray::Iterator` (`= T*`),
   `HashMap::Find` (`= TValue*`) and `HashSet::Find` cannot simply be wrapped in a lock. The
   substitutions: `Find(key, out)` / `Get(index, out)` for reads, `Visit`/`VisitOrInsert`/`Write`
   for mutation, `ForEach`/`Drain`/`Snapshot` for iteration, an **index** rather than a `T&` from
   `ConcurrentArray::PushBack`.
2. **A callback passed to `Visit`/`VisitOrInsert`/`ForEach`/`Drain` runs under a spinlock.** It must
   not block, must not allocate heavily or do I/O, must not take another PluSTL lock, and must not
   re-enter the same container. Copy what you need out and do the real work after it returns.
   (`ConcurrentString::Read`/`Write` run under a `shared_mutex` rather than a spinlock, but the
   same no-re-entry rule holds — the lock is not recursive.)
3. **`Size()` and friends are true when read, not when used.** Relaxed atomic loads: telemetry and
   "is there anything to do at all" fast-outs, never control flow that assumes the answer holds.

All containers are non-copyable and non-movable: each is meant to be owned by one subsystem for its
whole lifetime. Covered by `PluSTL/tests` (unit + stress, clean under TSan).

### `LockPrimitives.h`

| Symbol | Description |
|---|---|
| `constexpr SizeType kCacheLineSize` | `std::hardware_destructive_interference_size` (64 as fallback). Padding constant — same idiom as `Threading/TripleBuffer.h`. |
| `class SpinBackoff` | `Wait()` / `Reset()`. The one wait policy shared by everything here: `pause` a few times, then `yield()` after 64 spins. Used by `SpinLock` and by `ConcurrentArray`'s commit wait. |
| `class SpinLock` | `Lock()` / `TryLock()` / `Unlock()` / `IsLockedApprox()`. Test-and-test-and-set over `SpinBackoff`. **Not recursive**; for very short sections only (a few pointer hops). |
| `class ScopedSpinLock` | RAII guard for `SpinLock`. |
| `struct PaddedSpinLock` | A `SpinLock` padded out to its own cache line — what the stripes are made of. |
| `template StripeArray<Count>` | The lock half of a striped container: `Of(hash)` / `At(i)` / `LockAll()` / `UnlockAll()` / RAII `ScopedAll`. Power-of-two `Count`; "all" is always taken in ascending index order, which is what keeps the lock order global. |

### `Concurrent/Detail/` — the shared machinery

Not for direct use; listed so the duplication is easy to keep out of new containers.

| Symbol | Description |
|---|---|
| `Detail::StripedHashTable<TKey, TTraits, THasher>` | The whole striped chaining table: stripes, buckets, growth/rehash, node allocation, `Size`/`IsEmpty`/`BucketCount`/`LoadFactor`/`Contains`/`Remove`/`Clear`/`Reserve`/`Rehash`, plus the `InsertNode` / `VisitEntry` / `VisitOrInsertNode` / `ForEachEntry` / `DrainEntries` hooks. `ConcurrentHashMap` and `ConcurrentHashSet` are thin wrappers over it — they differ only in what a node stores (`Detail::KeyValueEntryTraits` vs `Detail::IdentityEntryTraits`) and in the names they publish. |
| `Detail::SharedGuarded<T>` | One value behind a `shared_mutex`: `Read` / `Write` / `Get` / `Assign` / `Take`. `Read`/`Write` return whatever the callback returns **by value** (the deduced `auto` strips the reference on purpose — rule 1). `ConcurrentString` is this plus one line per `String` method. |

### `ConcurrentHashMap<TKey, TValue, THasher = DefaultHash<TKey>>` — `HashMap`, striped

Striped-lock chaining map (64 stripes; bucket count is a power of two, so the index is a `&`, not a
`%`). A key's stripe is the low bits of its hash and therefore **independent** of the bucket count —
that is what lets a caller lock the stripe before reading the bucket array. Rehash takes every
stripe, in index order. Storage and striping come from `Detail::StripedHashTable`.

| Function | Description |
|---|---|
| `ConcurrentHashMap(std::initializer_list<std::pair<TKey, TValue>>)` | As on `HashMap`: a repeated key keeps its first value. There is no list `operator=`: other threads would see the map half-filled. `Clear()` and insert instead. |
| `bool Insert(const TKey&, const TValue&)` / `(TValue&&)` / `(TKey&&, TValue&&)` | `false` when the key already existed — `HashMap::Insert`. |
| `template bool Emplace(const TKey&, Args&&...)` | Constructs the value in place; does nothing when the key exists — `HashMap::Emplace`. |
| `bool InsertOrAssign(const TKey&, const TValue&)` / `(TValue&&)` | `true` = a new entry was created, `false` = an existing one was overwritten. |
| `bool Find(const TKey&, TValue& out) const` | Copies the value out; `false` on a miss (`out` untouched). `HashMap::Find` minus the `TValue*` it cannot hand out. |
| `TValue FindOr(const TKey&, const TValue& fallback) const` | The read half of `operator[]`, by value. Never inserts. |
| `bool Contains(const TKey&) const` | — |
| `bool Remove(const TKey&)` | `false` when the key was absent. The node is destroyed outside the spinlock. |
| `template Visit(const TKey&, Fn)` | `fn(TValue&)` under the stripe; `false` when the key is absent. |
| `template VisitOrInsert(const TKey&, Fn, const TValue& defaultValue)` | Inserts `defaultValue` when absent, then **always** calls `fn(TValue&)`. The accumulate primitive ("bump this key's counter, creating it on the first sample") and the write half of `operator[]`. |
| `template ForEach(Fn) const` | `fn(const TKey&, const TValue&)`, stripe by stripe. The map is **not** frozen for the whole walk. |
| `template Drain(Fn)` | `fn(const TKey&, TValue&&)` for everything, then empties the map — all in **one** critical section. |
| `HashMap<TKey,TValue,THasher> Snapshot() const` | A plain copy for readers that want a frozen view (UI panel, CSV export) or the iterators this type cannot have. |
| `SizeType Size()` / `bool IsEmpty()` / `SizeType BucketCount()` / `float LoadFactor()` | Atomic counters. |
| `void Reserve(SizeType)` / `void Rehash(SizeType)` | As on `HashMap`; `Rehash` rounds up to a power of two and never goes below `kMinBucketCount` nor below what the load factor needs. Both take every stripe. |
| `void Clear()` | Takes every stripe. |

### `ConcurrentHashSet<T, THasher = DefaultHash<T>>` — `HashSet`, striped

The same striping, but chaining instead of `HashSet`'s open addressing (open addressing moves
elements on growth, which fights striping). Shares `Detail::StripedHashTable` with the map above.

| Function | Description |
|---|---|
| `ConcurrentHashSet(std::initializer_list<T>)` | As on `HashSet`, including the `{n}` vs `(n)` caveat. No list `operator=`, same reason as the map. |
| `bool Insert(const T&)` / `(T&&)` | `false` when the element was already there — **this is the dedupe primitive**, no scan under a lock. |
| `template bool Emplace(Args&&...)` | Same contract, constructing in place. |
| `bool Contains(const T&) const` / `bool Remove(const T&)` | — |
| `template ForEach(Fn) const` | `fn(const T&)`, stripe by stripe. |
| `DynamicArray<T> DrainToArray()` / `template Drain(Fn)` | Empties the set and hands over its contents **in one critical section** — nothing can be lost or delivered twice between the drain and the processing. `Drain(fn)` is the same without materializing the array. |
| `HashSet<T,THasher> Snapshot() const` | A plain copy for a frozen view / iteration. |
| `SizeType Size()` / `bool IsEmpty()` / `SizeType BucketCount()` / `float LoadFactor()` | — |
| `void Reserve(SizeType)` / `void Rehash(SizeType)` / `void Clear()` | As on `HashSet`. |

### `ConcurrentQueue<T>` — `Queue` guarded; MPSC, drained in batches

Literally a `Queue<T>` behind a mutex, so it keeps that API — minus `Front`/`Back`/`operator[]`/
iterators, which rule 1 forbids — plus `Drain`.

| Function | Description |
|---|---|
| `ConcurrentQueue(std::initializer_list<T>)` / `operator=(std::initializer_list<T>)` | Pending batch in list order. Assignment swaps the whole batch under the lock, so no thread sees it half-written. |
| `void PushBack(const T&)` / `(T&&)` / `template EmplaceBack(Args&&...)` | — |
| `bool TryPopFront(T& out)` | `Queue::TryPopFront` minus the reference: `false` when empty. Takes the lock per element, so prefer `Drain` for a whole batch. |
| `bool PushBackUnique(const T&)` | Pushes only when an equal value is not already in the **pending batch**; `true` = added. |
| `template bool PushBackUniqueIf(const T&, Fn isSame)` | Same, with a caller-supplied identity test — for types where `operator==` is not "the same request" (a `TUsePointer` compares the pointer, not the UUID behind it). |
| `void Drain(Queue<T>& out)` | Moves the whole queue into `out` in **O(1)** (buffer swap) and leaves the queue empty; whatever `out` held is discarded and its storage recycled as the next write buffer. `out` **must** be a local of the draining function, never a member. |
| `bool Contains(const T&) const` | Is an equal value in the pending batch? Same O(n) caveat as `PushBackUnique`. |
| `SizeType Size()` / `bool IsEmpty()` / `SizeType Capacity()` / `void Reserve(SizeType)` / `void Clear()` | As on `Queue`; the counts follow rule 3 (stale the moment they are returned). |

### `ConcurrentRingQueue<T, SlotCount = 64>` — bounded, lock-free, SPSC

`SlotCount` must be a power of two; one slot is always kept free as the full/empty discriminator, so
the usable depth — what `Capacity()` reports — is `kMaxDepth == SlotCount - 1`. **Exactly one**
thread may call `TryPushBack` and **exactly one** may call `TryPopFront`.

| Function | Description |
|---|---|
| `bool TryPushBack(const T&)` / `(T&&)` | `false` when full. Being bounded, this is the one write here that can fail — hence `TryPushBack` rather than `PushBack`. |
| `bool TryPopFront(T& out)` | `false` when empty (`out` untouched). The slot is reset, so it does not keep a resource alive until the next wrap. |
| `SizeType Size()` / `bool IsEmpty()` / `bool IsFull()` / `static SizeType Capacity()` | `Capacity()` is the usable depth, not the slot count. |
| `kSlotCount` / `kMaxDepth` | Compile-time constants. |

### `ConcurrentArray<T, ChunkSize = 256, MaxChunks = 1024>` — append-only, **stable addresses**

What `DynamicArray` cannot be: an element's address never changes (growth allocates a new chunk;
existing chunks are never touched). Hence **no `Erase`, no insert-in-the-middle, no `PopBack`** —
this is the shape a slot map wants (`EngineObjectManager`), where reuse is the free list's job.
Capacity is bounded at `MaxCapacity() == ChunkSize * MaxChunks`.

| Function | Description |
|---|---|
| `ConcurrentArray(std::initializer_list<T>)` / `operator=(std::initializer_list<T>)` | Indices `0..n-1` in list order; the chunks are reserved first. Elements past `MaxCapacity()` are dropped, as `PushBack` drops them. Assignment is `Clear()` + pushes, so it has `Clear`'s contract: **exclusive**, no other operation in flight. |
| `SizeType PushBack(const T&)` / `(T&&)` / `template EmplaceBack(Args&&...)` | Returns the **index** (not a `T&` — rule 1) = the element's permanent address. Lock-free except when a new chunk is allocated. `InvalidIndex` when the chunk table is exhausted. |
| `void Reserve(SizeType)` | Allocates the chunks up front, so pushes under contention do not pay for the allocation. Never shrinks, capped at `MaxCapacity()`. |
| `bool Get(SizeType, T& out) const` | Copy-out read (`operator[]`/`At` cannot exist); `false` when the index is not published. |
| `bool Front(T& out) const` / `bool Back(T& out) const` | Copy-out `Front()`/`Back()`; `false` when empty. |
| `template bool Visit(SizeType, Fn)` (+ `const`) | `fn(T&)` in place — safe without a lock precisely because the element never moves. |
| `template ForEach(Fn)` (+ `const`) | `fn(SizeType index, T&)` over the published prefix. |
| `SizeType IndexOf(const T&) const` / `template SizeType IndexOfIf(Pred) const` / `bool Contains(const T&) const` | `DynamicArray`'s `IndexOf`/`FindIf`/`Contains`, by index instead of iterator; `InvalidIndex` on a miss (`== SizeType(-1)`, same as `DynamicArray::IndexOf`). |
| `SizeType Size()` / `bool IsEmpty()` | `Size()` is the length of the fully-constructed prefix. |
| `SizeType Capacity()` / `static SizeType MaxCapacity()` | `Capacity()` = what fits in the chunks already allocated, like `DynamicArray::Capacity()`. `MaxCapacity()` is the chunk-table ceiling. |
| `void Clear()` | **Not** concurrency-safe — no other operation may be in flight. Invalidates every index handed out so far. |

Two threads writing the **same** index is the caller's problem, exactly as it is for a plain array.

### `ConcurrentString`

`String`'s API over a `shared_mutex` (`Detail::SharedGuarded` does the locking), not a new string
implementation. A *copy* of a `String` is already thread-safe (SSO, no COW/refcount); the only
hazard is one instance mutated in place, and the sharp edge there is `CStr()`/`Data()`/`operator[]`
handing out a raw pointer into a buffer another thread may reallocate on the next `Append`. So
**`CStr()`, `Data()`, `operator[]` and iterators deliberately do not exist** — every read gives back
a value. For anything else, pass a plain `String` by value.

| Function | Description |
|---|---|
| `String Get() const` | A copy of the contents. |
| `SizeType Length()` / `SizeType Capacity()` / `bool IsEmpty()` | — |
| `SizeType Find(char/const char*, startPos = 0)` / `SizeType RFind(char, startPos = Npos)` | `Npos` on a miss, like `String`. |
| `bool Contains(const char*/const String&)` / `StartsWith(...)` / `EndsWith(...)` / `Equals(const String&/const char*)` / `int Compare(const String&)` / `operator==` / `operator!=` | Readers return values, never references. |
| `String Substring(start, length = Npos)` / `DynamicArray<String> Split(char/const char*)` / `String ToUpper()` / `String ToLower()` / `String Strip/StripLeft/StripRight(const char* chars = nullptr)` | Return fresh `String`s; the guarded value is untouched. |
| `void Assign(const String&/String&&/const char*)` / `operator=` / `Append(const String&/const char*)` / `operator+=` / `Clear()` | — |
| `void Insert(SizeType pos, const char*/const String&)` / `void Remove(SizeType start, SizeType length = Npos)` / `void ReplaceAt(SizeType, char)` / `ToUpperInPlace()` / `ToLowerInPlace()` / `StripInPlace/StripLeftInPlace/StripRightInPlace(const char* chars = nullptr)` | In-place edits, one critical section each. |
| `void Replace(const char* oldStr, const char* newStr)` | Forwards to `String::Replace` — **first occurrence only**, not all of them. |
| `void Reserve(SizeType)` | Grows only, exactly like `String::Reserve`. |
| `String Take()` | Empties the buffer and returns what it held, in one critical section — the "flush the accumulated log" primitive. |
| `template Read(Fn) const` | `fn(const String&)` under a `shared_lock` (several readers at once). Returns what the callback returns, **by value**. |
| `template Write(Fn)` | `fn(String&)` under a `unique_lock` — the read-modify-write escape hatch ("append a line, and flush when the buffer gets big"). |

---

## Logging — `PluBase/Log.h`

Logging, asserts, the integer/math aliases, `PluUUID` and thread affinity live in **PluBase** (`PluBase/`, its own shared library linked by `PluCore`), so other projects can use them without the engine. The API is unchanged; only the include paths moved to `PluBase/…`.

Makra spdlog. Wersje `PLU_CORE_*` logują na logger silnika, `PLU_*` na logger klienta/gry.
Format z placeholderami `{0}`, `{1}`, …

| Makro | Poziom |
|---|---|
| `PLU_TRACE(...)` / `PLU_CORE_TRACE(...)` | trace |
| `PLU_INFO(...)` / `PLU_CORE_INFO(...)` | info |
| `PLU_WARN(...)` / `PLU_CORE_WARN(...)` | warn |
| `PLU_ERROR(...)` / `PLU_CORE_ERROR(...)` | error |
| `PLU_CRITICAL(...)` / `PLU_CORE_CRITICAL(...)` | critical |

`Plu::Log::Init(coreLoggerName = "ENGINE", clientLoggerName = "APP")` creates both loggers; call it once at startup (the engine does, in `Application`). The names are what shows up in every log line.

PluSTL `String` can be passed to the log macros (and to any `fmt::format`) directly, without `.CStr()`: `PLU_INFO("Loaded {0}", name)`, `PLU_INFO(name)`. Format specs work as on any string (`{:>20}`, `{:?}`). The formatter is in `PluBase/StringFormat.h`, included by `Log.h`. `StringW` works only in wide format strings, and `Path` has no formatter, so log `path.ToString()`.

## Profilowanie / timery — `PluEngine/Timer.h` + `PluEngine/Profiler.h`

Pomiary czasu trafiają do globalnego rejestru `Profiler` (thread-safe singleton, mapa klucz → historia ostatnich 120 próbek + last/avg/min/max/calls). Podgląd w edytorze: panel **Profiler** (menu View). Każdy pomiar **zawsze** ląduje w rejestrze; log do konsoli jest opcjonalny.

**Wpisy są rozdzielone per wątek.** Klucz mapy to `Profiler::MakeKey(name, threadName)` = `"wątek|nazwa"`, a `ProfilerEntry` niesie `Name` i `ThreadName` osobno — ten sam timer zmierzony na Main i na Render daje dwa niezależne wpisy (wcześniej mieszały się w jeden). Wątek bierze się z `GetCurrentThreadName()` (patrz „Thread affinity"), więc **nowy wątek, który profilujesz, powinien zawołać `RegisterThreadName(...)` na wejściu** — inaczej pokaże się jako `Thread <id>`. Panel ma combo filtrujące po wątku (`All threads` = bez filtra).

**Staraj się stosować te timery często.** Gdy dodajesz lub ruszasz nietrywialną logikę — hot paths, pętle, kroki init/load, cokolwiek co może być wolne — domyślnie owijaj to w timer, zamiast czekać na problem z wydajnością. Są tanie i trafiają do panelu Profiler zamiast zaśmiecać konsolę, więc spokojnie można je zostawiać. Instrumentuj kod, zamiast zgadywać, gdzie idzie czas.

| Makro | Opis |
|---|---|
| `PLU_PROFILE_SCOPE(name)` | Scoped timer (RAII) — mierzy do końca scope'a, zapis tylko do rejestru. |
| `PLU_PROFILE_SCOPE_LOG(name)` | Jak wyżej + log do konsoli (progi TRACE/INFO/WARN wg czasu). |
| `PLU_TIMER_START(name[, logToConsole])` | Ręczny start timera; drugi arg (bool) włącza log do konsoli. |
| `PLU_TIMER_END(name)` | Ręczny stop timera o danej nazwie. |

| Funkcja `Profiler` | Opis |
|---|---|
| `Profiler::GetInstance()` | Singleton rejestru timingów. |
| `Record(name, durationMs)` | Dopisuje pomiar do historii wpisu `(name, bieżący wątek)` (zwykle wołane przez `Timer`). |
| `RecordForThread(name, threadName, durationMs)` | Jak wyżej, ale z jawną nazwą wątku — dla pomiarów zbieranych gdzie indziej niż powstały (np. GPU timery). |
| `Snapshot()` | Kopia rejestru (`HashMap<String, ProfilerEntry>`, klucz = `MakeKey`) do bezpiecznego odczytu (np. panel). |
| `SnapshotThreadNames()` | Posortowana `DynamicArray<String>` wątków, z których są pomiary — źródło listy dla filtra w panelu. |
| `Profiler::MakeKey(name, threadName)` | Klucz wpisu: `"wątek\|nazwa"`. |
| `Clear()` | Czyści wszystkie timingi. |
| `BuildCsv(threadFilter = "")` | The registry as CSV text — summary columns plus the sample history unwrapped chronologically into fixed `Sample0..SampleN` columns. Returns text only; pair it with `DiskManager::SaveText`. Empty filter = all threads. |

Export from the UI: the **Profiler** panel's `Export CSV` button asks for a destination and writes `BuildCsv` there, honouring the panel's current thread filter.

Export from a script: `--profiler-export-after <seconds>` makes `Application::Run` write the CSV once, that many seconds after the main loop starts, then carry on running (kill the process or close the window when done). `--profiler-export-path <path>` picks the destination (default `profiler.csv` relative to the working directory). Unlike the panel button there is no thread filter — the dump holds every thread. The arguments are registered by `Application::AddEngineArguments(parser)`, which each executable's `main()` calls before `parse_args`; an app that skips it simply has no such flags (reading them is guarded, not an error).

### FPS per-wątek — `PluEngine/PluUtils.h` (`namespace Plu`)

Wątek Main (pętla gry/UI) i wątek Render chodzą niezależnie (rozdzielone przez TripleBuffer `RenderSnapshot`), więc mają różne tempo klatek. Każda pętla publikuje swoją deltę przez setter; gettery zwracają FPS. Wszystko thread-safe (atomiki). Settery woła silnik (`Application::Run` dla Main; dla Render — renderer, gdy znów będzie istniał) — w kodzie zwykle wołasz tylko gettery.

| Funkcja | Opis |
|---|---|
| `float GetMainThreadFPS()` | FPS wątku Main (z ostatniej delty pętli głównej). `PLU_FUNCTION` (Python). |
| `float GetRenderThreadFPS()` | Render thread FPS, measured **between presents** (not loop iterations). Gaps over 0.1 s are an idle stretch under power saving and are not published, so the value holds the last real frame rate. `PLU_FUNCTION` (Python). |
| `void SetMainThreadDeltaTime(float s)` | Publikuje deltę Main (woła silnik — nie ruszaj). |
| `void SetRenderThreadDeltaTime(float s)` | Publikuje deltę Render (woła silnik — nie ruszaj). |

### Power saving / frames on demand — `PluEngine/FrameDemand.h` (`namespace Plu`)

With power saving on (editor setting `Power Saving`, default on; never in PIE, never in Runtime) the main
loop sleeps on OS events and the render thread presents only what is new. Frames are produced on demand:
every OS event asks for them automatically. **Anything that animates without input must ask itself**, or
it freezes until the mouse moves. All functions are thread-safe.

| Function | Use |
|---|---|
| `RequestRedraw()` | Something changed: frames for the next `kRedrawSettleSeconds` (1 s). Called for every OS event except a bare pointer move; call it when background work finishes (asset loaded, file watcher fired). |
| `RequestProbe()` | Something happened that may not change the picture: **probe frames** for the next second. Called for mouse motion. The UI is built, but published only if its draw data differs from what is on screen, and the scene is not re-rendered. |
| `IsProbeFrame()` / `SetProbeFrame(bool)` | Whether the frame being built is a probe frame (main thread; set by `Application::Run`). Check it before publishing anything to the render thread from a tick. |
| `RequestContinuousRedraw()` | Full frame rate for as long as it keeps being called — covers the next frame only. Call each frame you draw while animating (playing preview, running import). |
| `RequestRedrawAfter(float seconds)` | One frame no later than `seconds` from now. Re-request each frame for a slow periodic refresh; stats panels use `kStatsRefreshSeconds` (0.5 s = 2 Hz). |
| `SetPowerSavingEnabled(bool)` / `IsPowerSavingEnabled()` | Global switch. Off by default; the editor sets it from `EditorSettings::PowerSaving`. |
| `ConsumeFrameDemand()` | `Application::Run` only. |
| `SetFrameDemandWakeCallback(fn)` | `Application` only — how an off-thread request breaks the event wait. |

**Probe frames and the scene.** A pointer move with no button held never re-renders the scene — only a
changed ImGui frame is presented (over the unchanged scene image). Scene state that reacts to plain hover
therefore needs `RequestRedraw()` from whoever changes it.

Related hooks: `Application::OnIdleTick(dt)` (runs instead of `OnTick` while idle, ~4 Hz — cheap
housekeeping only), `Application::WantsContinuousFrames()` (editor: `IsInPIE()`).

### Liczniki renderu (draw calls / instancje / culling) — `PluEngine/PluUtils.h` (`namespace Plu`)

Ten sam wzorzec co FPS per-wątek: `Renderer::RenderSnapshot` (render thread) liczy realne draw calle podczas rysowania (po batchowaniu/cullingu) i publikuje finalne wartości klatki tu; panel **Render / GPU** (main thread) czyta gettery. Bezpośredni odczyt `RenderSnapshot::StatDrawCalls`/`StatInstancesDrawn`/`StatCulledCount` z main threadu **nie jest bezpieczny** (wyścig z render threadem) — te pola to tylko roboczy akumulator wewnątrz `Renderer::RenderSnapshot`.

| Funkcja | Opis |
|---|---|
| `UInt32 GetStatDrawCalls()` | Realne draw calle ostatniej klatki (main pass **i** pass cieni). `PLU_FUNCTION` (Python). |
| `UInt32 GetStatInstancesDrawn()` | Suma narysowanych instancji (niezależnie od tego, czy poszły jednym `glDrawElementsInstanced`, czy fallbackiem). `PLU_FUNCTION` (Python). |
| `UInt32 GetStatCulledCount()` | Ile instancji odpadło przez culling — kamerowy **plus** per-kaskadowy culling casterów cieni (jeden obiekt liczy się wielokrotnie, gdy wypada z kilku kaskad). `PLU_FUNCTION` (Python). |
| `void SetRenderFrameStats(UInt32 drawCalls, UInt32 instancesDrawn, UInt32 culledCount)` | Publikuje liczniki klatki (woła silnik — nie ruszaj). |

### Particle spawner state — `PluEngine/Effects/Particles/ParticleSpawner.h` (`namespace Plu`)

Particles used to be simulated on the render thread, which is gone; the spawner API is still there.

| Symbol | Description |
|---|---|
| `ParticleSpawnerDebugStats ParticleSpawner::GatherDebugStats() const` | (`PluEngine/Effects/Particles/ParticleSpawner.h`) Render thread. Alive/pool/free counts, synced request counter, loop phase, transform, and over alive particles: AABB, avg/max speed, lifetime-left range. O(alive particles). |
| `const float* ParticleSpawner::GetPositions() const` / `UInt32 GetAliveCount() const` | Render thread. Alive particles after the last tick as interleaved xyz (`GetAliveCount() * 3` floats). The spawner keeps particles as dense SoA with swap-remove, so the order is **not stable** and the pointer dies with the next sync/tick. |
| `const HashMap<UInt64, TOwningPointer<ParticleSpawnerComponent>>& SceneWorld::GetParticleSpawnerComponents() const` | Main thread. Live spawner components by component UUID — the same UUID the render-side stats use. |

## Debug / asserts — `PluBase/Assert.h` (pulled in by `PluEngine/Core.h`)

| Makro | Opis |
|---|---|
| `PLU_ASSERT(x, msg...)` | Asercja na loggerze klienta (tylko `PLU_DEBUG`). |
| `PLU_CORE_ASSERT(x, msg...)` | Asercja na loggerze silnika (tylko `PLU_DEBUG`). |
| `PLU_DEBUGBREAK()` | Przerwanie debuggera (`__debugbreak` / `SIGTRAP`); no-op poza debugiem. |
| `PLU_ENABLE_ASSERTS` | Defined by `PluBase/Base.h` when `PLU_DEBUG` is (the PluBase target sets `PLU_DEBUG` for Debug); define it yourself to keep asserts in other configurations. |

---

## Thread affinity — `PluBase/ThreadAffinity.h` (`namespace Plu`)

Identyfikacja wątku głównego dla egzekwowania thread-confinementu (multithreading: core mutowany tylko na main, render czyta snapshot) + nazwy wątków dla diagnostyki.

| Funkcja | Opis |
|---|---|
| `RegisterMainThread()` | Zapisuje bieżący wątek jako główny i nazywa go `"Main"`. Wołane RAZ, na main, w `Application::EngineInit`. |
| `GetMainThreadId()` | `std::thread::id` zarejestrowanego wątku głównego (domyślny id, jeśli nie zarejestrowano). |
| `IsOnMainThread()` | `true`, gdy bieżący wątek == główny. Zwraca `true` także przed rejestracją (brak fałszywych asercji w pre-init/narzędziach). Używaj w `PLU_CORE_ASSERT` do guardów confinementu. |
| `RegisterThreadName(name)` | Nazywa bieżący wątek (thread-local). Wołaj raz, na wejściu wątku — np. `RenderingManager::RenderThreadEnter` ustawia `"Render"`. |
| `GetCurrentThreadName()` | Nazwa bieżącego wątku; nigdy pusta — fallback to `"Main"` dla zarejestrowanego maina, inaczej `"Thread <id>"`. Używane przez `Profiler` do grupowania wpisów. |

Confinement-guarded (prywatny `CheckOwnerThread()` = `PLU_CORE_ASSERT(IsOnMainThread(), ...)`, no-op w release): `EngineAssetManager` — mutacje rejestru assetów tylko na main (etap 03); `EngineObjectManager` — już **nie** main-confined dla create/destroy (slot-mapa chroniona `shared_mutex`, affinity per-obiekt przez wskaźniki — patrz niżej), `CheckOwnerThread` został tylko w wolnym editor-introspekcyjnym `GetAllObjectsOfClass`.

### Thread pool — `PluEngine/ThreadPool/ThreadPool.h` (`namespace Plu`, `ApplicationInfo::AppThreadPool`)

| Function | Description |
|---|---|
| `Run(task, priority = BACKGROUND)` | Queues a `MoveOnlyFunction<void()>` on a worker. `FRAME` tasks are taken before `BACKGROUND` ones. Fire-and-forget: no completion handle. |
| `ParallelFor(count, body, priority = FRAME)` | Calls `body(size_t index)` once per index in `[0, count)` on the workers **and the calling thread**; returns when all calls finished. Dynamic one-at-a-time scheduling; does not wait for helper tasks that never got a worker. First exception from `body` cancels the rest and is rethrown. Serial when called from one of the pool's workers. `body` must not dispatch events or call GL, and may create owned objects only under a `ThreadCreationLock` opened inside it (helpers do not inherit the caller's) — collect results per index, act on them after the call. See `MULTITHREADING.md`. |
| `GetThreadCount()` | Number of workers (hardware threads − 2, at least 2). |
| `IsCurrentThreadWorker()` | `true` on one of this pool's worker threads. |

### Kontrakt thread-affinity wskaźników — `PluSTL/Pointers/` (`namespace Plu`)

Every object is **pinned to a thread**, named by the `ThreadOwnerToken` its control block points at (`ControlBlockBase::ownerToken`, taken when the block is constructed = when the raw pointer is first wrapped). Outside a `ThreadCreationLock` that is the creating thread's default token and the owner never changes; under a lock it is the lock's token, whose owner becomes the target thread when the lock ends (see "Creating objects for another thread" below). Contract: **owning pointers are used only on the owning thread; other threads get `TUsePointer` (read-only observation) or an owning pointer moved to them.** The checks exist under `!defined(NDEBUG) && !defined(PLU_DISABLE_PTR_THREAD_CHECKS)` (`PLU_PTR_THREAD_CHECKS` is 1); the macro is `PLU_PTR_ASSERT_OWNER(control)`, and a null control block or a null token (a build without checks) passes. `TOwningPointer::IsOwnedByCurrentThread()` asks the same question without asserting.

| Operacja | Wątek | Uwaga |
|---|---|---|
| `TOwningPointer`: copy ctor/assign (też konwertujące), `operator->`, `operator*`, `Release()` (= dtor, `=nullptr`, `=raw`, oraz move-**assign**, also converting, który releasuje stary cel), owning `DynamicCast`/`StaticCast` | **tylko wątek-właściciel** | assert przy naruszeniu |
| `TOwningPointer`: `Get()`/`GetRaw()`, `operator bool`, `==`/`!=`, `std::hash`, `IsOwnedByCurrentThread()`, **move ctor** (also converting), move-assign into a null pointer | dowolny | escape-hatch: surowy odczyt / null-check / tożsamość / transfer |
| `TUsePointer` — cała klasa (trzymanie, kopia, `operator->`, deref) | **dowolny** | kanał cross-thread |

**Uwaga — to lifetime, nie synchronizacja.** `TUsePointer` pozwala bezpiecznie *trzymać i deref'ować* uchwyt z innego wątku, ale **nie chroni pól obiektu przed wyścigiem danych**. Współdzielone dane między wątkami → przez snapshot (`RenderSnapshot`/`TripleBuffer`), nie przez deref use-ptr. Warstwa wskaźników pilnuje tylko refcountu/lifetime i łapie przypadkowe przekroczenie wątku owningiem.

**Converting move.** `TOwningPointer<Base> b = std::move(derived)` (and the assignment) moves the reference: no count changes, the source becomes null, and nothing checks the source's owner, so it works on any thread. Converting from an lvalue still copies.

#### Creating objects for another thread — `PluSTL/Pointers/ThreadObjectCreation.h`

Not part of `PluSTL_FWD.h`; include it where you need it. A worker builds owned objects while a lock is open, and everything it built passes to the target thread when the lock ends. Rules and examples: `MULTITHREADING.md`.

| Type / function | Description |
|---|---|
| `ThreadObjectCreationContext(std::thread::id target)` | Says which thread gets the objects. Immutable, workers may share one. An empty id asserts. |
| `ThreadCreationLock(context)` | Stack only, non-copyable, non-movable. While open, control blocks created on this thread (nested ones and plain `CreateOwning` / `TOwningPointer(raw)` too) belong to this thread; when it ends they all belong to the target, with one atomic store. Locks nest in LIFO order and end on the thread that started them, also during unwinding. |
| `lock.Release()` | Ends the lock early; idempotent. |
| `lock.OnRelease(callback)` | Runs a `MoveOnlyFunction<void()>` on this thread after the owner changed, in registration order. Must not throw; may only move the handed-off owners. |
| `lock.IsCurrent()` / `ThreadCreationLock::IsAnyOpenOnThisThread()` | Open and innermost on this thread (without checks: open) / any lock open on this thread (always false without checks). For asserts. |
| `CreateOwningForThread<T>(lock, args...)` | `CreateOwning<T>` plus a Debug assert that `lock` is the current one. Returns `TOwningPointer<T>`. |
| `EngineObjectManager::CreateObjectForThread<T>(lock, args...)` / `(lock, const TypeInfo*)` | `CreateObject` for the lock's target thread. Returns a `TUsePointer` for configuring the object; the handle is set but not valid (and `DestroyObject` ignores it) until the lock ends and the object is published. Python types assert and give null. Plain `CreateObject` under an open lock asserts. |

**Externally owned objects / custom control blocks.** `TOwningPointer<T>::AdoptControlBlock(ControlBlock<T>* block)` wraps a freshly constructed control block (strong = weak = 1, not yet shared) — the way to attach extra state to an object's refcount. Setting `ControlBlockBase::externallyOwned` makes the last owner only drop its reference instead of deleting the object. The engine uses both for Python-created objects: `PyControlBlock` in `Scripting/PythonPointers.h` holds the `pybind11::object` keeper, and `OwnerFromPython` adopts it. `EngineObjectConc<T>` (T is or derives from `EngineObject`) is an engine concept and lives in `Core/Objects/EngineObject.h`, not in PluSTL.

Konsekwencje praktyczne: zasoby GL (`FrameBuffer`/`Texture`) tworzone na render threadzie są render-owned (owner = render thread) — owning działa na renderze, main co najwyżej obserwuje przez `TUsePointer`. `EngineObjectManager` jest re-entrant-safe: `CreateObject` konstruuje obiekt PRZED `unique_lock`, `DestroyObject` odczepia slot pod lockiem i niszczy obiekt PO zwolnieniu locka (`shared_mutex` jest nierekurencyjny).

---

## Physics — `PluEngine/Physics/` (`namespace Plu`)

> Rewritten on the `physics-rework` branch (September 2026). The previous API — `PhysicsWorld::Raycast`,
> `StaticMeshCollisionBuilder`, `PhysicsCompoundShape`, per-sub-shape `PluPhysicsMaterial`,
> `Physics{Box,Sphere,Capsule}Component`, `SceneWorld::GetPhysicsWorld()`, `GameObject::GetPhysicsBody()` — is gone.
> The legacy collision config still exists in `Core/CollisionChannels.h` (`CollisionProfileRef`, `ActiveCollisionConfig()`,
> persisted with the project), but the new physics does not read it — it uses `PhysicsChannelsManager` below.

**Physics channels** (`Gameplay/Physics/PhysicsChannels.h`) — `PhysicsChannelsManager::GetInstance()` owns the project's channels (`PhysicsCollisionChannel`: `String Name`, `PhysicsCollisionResponse DefaultResponse` = `Ignore` / `Overlap` / `Block`). A pair of channels uses the weaker of the two responses. A channel's id is its slot index and **never shifts**: bodies bake it into their Jolt `ObjectLayer` (`id << 1 | moving`). Removing a channel frees its slot onto a free list, and the next added channel reuses the most recently freed id. Ids are **runtime-only** — nothing persists them; saved data refers to channels by name. `"Default"` always lives at id 0 and cannot be removed. Edited in Project Settings → Physics Channels.

| Function | Description |
|---|---|
| `void AddChannel(name, defaultResponse = Block)` / `void RemoveChannel(name)` | Add (empty or duplicate names are rejected with an error) / remove by name. |
| `PhysicsCollisionChannel* GetChannel(name)` / `GetChannelById(UInt16 id) const` | Lookup; null when missing, out of range or removed. |
| `UInt16 GetChannelId(channel)` | Id of a live channel, `kInvalidChannelId` otherwise. |
| `DynamicArray<String> GetAllChannels()` | Names of live channels in id order (cached until the set changes). |
| `bool CanBeCompletelyIgnored(layerA, layerB)` / `bool CanBlock(layerA, layerB)` | Take Jolt `ObjectLayer`s. `CanBlock` resolves a layer whose channel was removed to `Default`. |
| `nlohmann::json SaveToJson() const` / `bool LoadFromJson(json)` | `{ "Version": 1, "Channels": [ { "Name", "DefaultResponse" } ] }`. Loading replaces all channels (ids are assigned anew in file order); a `"Default"` entry only sets Default's response, duplicate names are skipped with a warning. |
| `bool SaveToJsonFile(PathW)` / `bool LoadFromJsonFile(PathW)` | Editor storage: `<project>/Config/PhysicsChannels.json` (`EditorProjectManager::GetPhysicsChannelsConfigPath()` / `SavePhysicsChannels()`). Loaded in `OpenProject`, saved on every edit in the panel and on shutdown. |
| `bool SaveToBinaryFile(PathW)` / `bool LoadFromBinaryFile(PathW)` | Shipped build: `BuildProjectForShipment` writes `ProjectDist/PhysicsChannels.bin`, `RuntimeApp::OnInit` reads it from next to the executable. Layout: `UInt32` magic `"PLCH"`, `UInt32` version (2), `UInt32` count, then per channel `UInt8` response, length-prefixed name. |

Every `Load*` resets to just `"Default"` and returns `false` when the file is missing or invalid. `TypeSerializer<PhysicsCollisionChannel>` is a reference by name: `Serialize` writes just the name string, `Deserialize` points at the manager's channel of that name and falls back to `"Default"` (with an error) when the name does not exist, `EditorControl` is a dropdown of the project's channels. It is written for `TUsePointer<PhysicsCollisionChannel>` properties: `TypeSerializer<TUsePointer<T>>` passes the raw object to `Serialize` but the `TUsePointer` itself to `Deserialize`/`EditorControl`.

**BoundingBox** (`Core/BoundingBox.h`) — `PLU_STRUCT`, fields `Vec2 X/Y/Z` (min/max per axis):

| Function | Description |
|---|---|
| `String BoundingBox::ToString()` | Text form of the box. |
| `Vec3 BoundingBox::GetCenter() const` | Box centre. |
| `Vec3 BoundingBox::GetExtent() const` | Half size (extent). |
| `Vec3 BoundingBox::FitCamera(Vec3 origin, Vec3 rot, Vec2 aspect, float FOV) const` | Camera position that fits the whole box in frame ("frame selected"). `rot` and the vertical `FOV` in degrees, `aspect` = viewport size. |
| `BoundingBox BoundingBox::Add(const BoundingBox& other) const` | Union of two boxes. |
| `BoundingBox BoundingBox::Multiply(Vec3 multiplier) const` | Scales the box. |
| `BoundingBox CreateBoundingBoxForStaticMesh(StaticMesh*)` | Box around a static mesh. |
| `BoundingBox CreateBoundingBox(DynamicArray<Vec3> points)` | Box around a point set. |

**Physics world per scene** (`Physics/JoltIntializer.h`, `namespace Plu::JoltPhysics`) — every `SceneWorld` (including editor overlay, preview and PIE worlds) gets its own `PhysicsWorld`. The physics module creates it on the `SceneManager` event `"NewWorldBeforeLoad"` and destroys it on `"UnloadWorld"`; `SceneWorld` itself knows nothing about physics.

| Function | Description |
|---|---|
| `TUsePointer<PhysicsWorld> GetPhysicsWorldBySceneHandle(EngineObjectHandle sceneHandle)` | The physics world of a scene, or null. The only way in from outside the physics module — e.g. `GetPhysicsWorldBySceneHandle(sceneManager->GetCurrentWorld()->GetObjectHandle())`. |
| `TOwningPointer<JPH::JobSystem> GetJoltThreadPool()` | Shared Jolt job system (hardware threads − 2, at least 2). |

**`PhysicsWorld`** (`Physics/PhysicsWorld.h`, `EngineObject`):

| Function / field | Description |
|---|---|
| `void OnUpdate(float deltaTime, bool updateBodies)` | Rebuilds bodies queued since the last call (created deferred and inserted in one `AddBodiesPrepare`/`AddBodiesFinalize` batch per activation mode; a batch of 256+ bodies also runs `JPH::PhysicsSystem::OptimizeBroadPhase`), steps Jolt (only when `updateBodies`), writes back the transforms of the bodies that actually moved and packs debug geometry. The write-back is deliberately narrow: nothing at all when `updateBodies` is false (nothing was simulated), and otherwise only for bodies Jolt reports as active, plus one last pass for a body that has just fallen asleep (`PhysicsBody::WasActiveOnLastSync`). Writing a transform marks the object and its whole component subtree for world-matrix regeneration, so syncing bodies that cannot have moved made every static prop rebuild its matrices every frame — that alone was 10 ms of `RenderSnapshotBuilder::BatchStaticMeshes` on a 2000-component scene. Driven by the scene's `"PhysicsTick"` event, which `SceneWorld::TickScene` dispatches — so in the editor it only simulates in PIE. Outside PIE the editor calls `OnUpdate(dt, false)` itself (`SceneViewportPanel`, `StaticMeshViewportPanel`) to get rebuilds and debug drawing without simulation. |
| `void RebuildObjectCollision(UInt64 objectUuid, bool deferAdd = false)` | Rebuilds the object's body right away. Normally not needed: component add/remove, collider shape changes and component transform changes queue a rebuild through events. Removes the body when the object is gone or no longer qualifies. `deferAdd` creates the body without inserting it; it goes in at the next batch flush inside `OnUpdate`. |
| `void RebuildObjectsThatUseMesh(StaticMesh*)` | Editor-only. Rebuilds every body built from this mesh — call after changing the mesh's collision type. |
| `RaycastHitInfo ShootRaycast(Vec3 start, Vec3 end, const DynamicArray<UInt64>& ignoredObjectUuids = {})` / `ShootRaycast(Vec3 start, Vec3 direction, float length, ignoredObjectUuids = {})` | Closest hit along the segment (`direction` is not normalised here), skipping the bodies of the listed objects (`JPH::IgnoreMultipleBodiesFilter`). No layer/channel filtering yet. Gameplay code goes through `SceneWorld::ShootRaycast` instead. |
| `unsigned int GetNumOfBodies() const` | Body count in the Jolt system. Capped at `kMaxBodies` (65536) per world, statics included; past it body creation fails with a logged error. |
| `PhysicsDebugRenderMode DebugRenderMode` / `Vec3 DebugLineColor` / `Vec3 DebugPointColor` | `NONE` / `POINTS` / `WIREFRAME`. Not persisted; a PIE world starts at `NONE`. |

**Raycasts** (`Gameplay/RaycastInfo.h`, `Gameplay/Scenes/SceneWorld.h`) — gameplay and Python cast rays through the scene, which dispatches `"Raycast"` with a `RaycastRequest` that the physics world fills in. Only bodies that exist are hit: an object spawned this frame gets its body at the next physics tick.

| Function / type | Description |
|---|---|
| `RaycastHitInfo SceneWorld::ShootRaycast(const Vec3& start, const Vec3& end, const DynamicArray<GameObject*>& ignoredObjects = {})` | Closest hit between two world-space points, skipping the bodies of `ignoredObjects` (null entries allowed; Python: a list, e.g. `[self]`). Jolt treats convex shapes as solid, so a ray starting inside the caster's own collider hits it at distance 0 — pass the caster here. `PLU_FUNCTION(PyExport)`. Never hits when the world has no physics world. |
| `RaycastHitInfo SceneWorld::ShootRaycastInDirection(const Vec3& start, const Vec3& direction, float length, const DynamicArray<GameObject*>& ignoredObjects = {})` | Same, ending at `start + normalize(direction) * length`; a zero `direction` returns no hit. |
| `RaycastHitInfo` | `PLU_STRUCT`: `bool Hit`, `Vec3 HitLocation`, `Vec3 HitNormal` (unit, world space), `float HitDistance` (metres from `TraceStart`), `float HitFraction` (0 at `TraceStart`, 1 at `TraceEnd`; 1 on a miss), `bool StartedInside` (ray began inside a convex shape — fraction 0, normal is of the nearest surface), `Vec3 TraceStart`/`TraceEnd` (always filled, even on a miss or with no physics world), `TUsePointer<GameObject> HitObject`, `TUsePointer<WorldComponent> HitWorldComponent`. Python: read-only fields plus `GetHitObject()` / `GetHitWorldComponent()`. `HitObject` owns the hit body; `HitWorldComponent` is the collider or `StaticMeshComponent` whose sub-shape was hit. |

**Bodies and colliders** (`Gameplay/Components/`) — a `GameObject` gets a body when it has a `PhysicsBodyComponent` **and** at least one collider: a `PhysicsColliderComponent` subclass or a `StaticMeshComponent` whose mesh has a collision type set. All of the object's colliders are merged into one `JPH::StaticCompoundShape`, placed with each component's `GetMatrixRelativeToGameObject()` (so attached components work) and scaled with `JPH::ScaledShape`. One body per object.

| Class | Description |
|---|---|
| `PhysicsBodyComponent` | `BodyType Type` (`Static` / `Dynamic` / `Kinematic`), `Friction`, `Restitution`, `Mass` (not reflected yet), `TUsePointer<PhysicsCollisionChannel> CollisionChannel` (dropdown, saved by name; `SetCollisionChannel` updates the live body's layer, a null channel falls back to `Default`). Methods (`PLU_FUNCTION`, Python): `Get/SetLinearVelocity`, `AddLinearVelocity`, `Get/SetAngularVelocity`, `Get/SetFriction`, `Get/SetRestitution`, `AddForce`, `AddTorque`, `AddImpulse`, `AddAngularImpulse`. Each one dispatches a component event that the physics world answers; without a body the getters return the component's own field. `SetBodyType` dispatches `"SetBodyType"`, which nothing handles yet. |
| `PhysicsColliderComponent` | Abstract `WorldComponent`; `virtual JPH::ShapeRefC GetShape() = 0`. A subclass dispatches `"ShapeChanged"` from its setters to get the body rebuilt. |
| `PhysicsBoxColliderComponent` | `Vec3 BoxSize` — passed straight to `JPH::BoxShape`, so it is the **half** extent (the default `{1,1,1}` is a 2 m box). |
| `PhysicsSphereColliderComponent` | `float SphereRadius`. |
| `PhysicsCylinderColliderComponent` | `float HalfHeight`, `float Radius`. |

Body transforms are world space: after each step the world calls `GameObject::SetObjectLocation/Rotation` for the bodies that moved (see `OnUpdate` above — static and sleeping bodies are skipped), and a guard flag stops the resulting `"LocationChange"`/`"RotationChange"` events from being pushed back into the body. Moving an object from code or the editor goes the other way through the same events. `WorldComponent::AttachTo` does not trigger a rebuild on its own.

**Static mesh collision** (`Physics/StaticMeshCollision.h`) — a `StaticMesh` stores the chosen collision as a type name, `String CollisionName`, and `TOwningPointer<IStaticMeshCollisionData> CollisionData` is constructed from `TypeRegistry` by that name when a body is built. Saved in the binary mesh file (version 3); version 2 files load with collision dropped and a warning — re-save the mesh.

| Type | Shape |
|---|---|
| `StaticMeshPerVertexCollisionData` | `JPH::MeshShape` from every triangle (winding swapped back to CCW — the importer stores CW). Static bodies only in practice. |
| `StaticMeshApproximateCollisionData` | `JPH::ConvexHullShape` from every vertex. |
| `StaticMeshBoundingBoxCollisionData` | `JPH::BoxShape` of the mesh bounds; `GetOffset` = bounds centre × scale. |
| `StaticMeshCollisionSphereCollisionData` | `JPH::SphereShape` enclosing the bounds; `GetOffset` = bounds centre × scale. |

`IStaticMeshCollisionData`: `virtual JPH::ShapeRefC GetShape(StaticMesh*) = 0`, `virtual Vec3 GetOffset(StaticMesh*, Vec3 scale)` (default zero). New collision kinds are new `PLU_STRUCT` subclasses — the static mesh details panel lists every struct derived from `IStaticMeshCollisionData`.

Built shapes are cached in function-local maps (per mesh UUID for per-vertex/convex hull, per size for box/sphere, per shape+scale for `ScaledShape`) and **never invalidated**: after re-importing or editing a mesh's geometry the old shape stays until restart.

Jolt adds a sub-shape's `GetCenterOfMass()` itself when building a compound, so the offset passed to `CompoundShapeSettings::AddShape` must not include it (a convex hull's origin is already moved to its COM). The opposite applies when drawing a shape directly (`JoltShapeExtractor::ExtractTriangles` — triangles come out COM-centred): add `Shape->GetCenterOfMass()` yourself.

**Collision layers** (`Physics/PhysicsLayers.h`, `namespace Plu::CollisionLayers`) — `STATIC = 0`, `DYNAMIC = 1`, `NUM_LAYERS = 2`; `Static` bodies go to `STATIC`, `Dynamic` and `Kinematic` to `DYNAMIC`. The broadphase filters in `Physics/PhysicsCollisionRules.h` are Jolt infrastructure, not called directly. Jolt from vcpkg is built without C++ RTTI, so `JPH::GroupFilter` and `JPH::PhysicsMaterial` cannot be subclassed (undefined typeinfo at link time) — per-pair filtering has to go through a `JPH::ContactListener`.

**Overlap events** — `PluContactListener` (`Physics/PhysicsCollisionRules.h`) turns a contact into a sensor contact when `PhysicsChannelsManager::CanBlock` says the pair of channels does not block, and queues it. After each step `PhysicsWorld::OnUpdate` drains the queue on the main thread and calls `GameObject::OnOverlapBegin(component, otherObject, otherComponent)` / `OnOverlapEnd(...)` on both objects (`PyOverride`, so Python objects can handle them). Identification: a body's `mUserData` is its object's UUID (`PhysicsBody` ctor `UserData`), a compound sub-shape's `mUserData` is an index into `PhysicsWorld::mCollidersPerObject` (component UUIDs in `AddShape` order). A body with a single collider is not a compound at all — `StaticCompoundShapeSettings::Create` collapses one sub-shape into the shape itself (or a `RotatedTranslatedShape`) — so a non-compound body shape means collider index 0. Begin/end are counted per (object, component) pair, so a mesh collider touching with several triangles, or a body rebuilt mid-overlap (static body moved, collider changed), gives exactly one begin and one end. Gameplay only ever gets them in pairs: a begin dropped at dispatch (an earlier overlap callback in the same batch removed one of the components) drops its end too. An end still reaches the surviving object, with `otherObject`/`otherComponent` null when the other side was destroyed.

**Debug drawing** — `DebugDrawAdapter` (`Gameplay/Debug/DebugDrawAdapter.h`), reached through `SceneWorld::GetDebugDraw()` (`PyExport`, returns `DebugDrawAdapter*`; in Python `world.GetDebugDraw().DrawDebugLine(...)`). The single entry point for debug geometry: gameplay, scripts, physics debug and editor gizmos all go through it into the world's per-frame buffers, which `RenderSnapshotBuilder` drains into the snapshot (`MULTITHREADING.md`, debug draw channel). Main thread only. Positions/sizes in metres, rotations as engine Euler **degrees**, cone angles in degrees. Every draw takes `Duration` (seconds): `0` = this frame only, `> 0` = kept that long (draws with the same duration in one frame share a batch). All methods are `PyExport`.

| Function | Description |
|---|---|
| `DrawDebugLine(Start, End, Color, Duration = 0)` | Line segment. |
| `DrawDebugPoint(Point, Color, Duration = 0)` | Point (GL_POINTS, `RenderSnapshot::DebugPointSize` px). |
| `DrawDebugArrow(Start, End, Color, HeadSize = 0.2, Duration = 0)` | Line with a four-spoke head at `End`; the head is clamped to the arrow length. |
| `DrawDebugBox(Center, HalfExtent, Color, Duration = 0)` | Axis-aligned box. |
| `DrawDebugOrientedBox(Center, HalfExtent, Rotation, Color, Duration = 0)` | Box rotated around its centre. |
| `DrawDebugBounds(Min, Max, Color, Duration = 0)` | Axis-aligned box from min/max corners (AABBs, particle bounds). |
| `DrawDebugSphere(Center, Radius, Color, Duration = 0, Segments = 32)` | Three axis-aligned great circles (`AppendSphereWireframe`). |
| `DrawDebugCircle(Center, Normal, Radius, Color, Duration = 0, Segments = 32)` | Circle in the plane perpendicular to `Normal`. |
| `DrawDebugCone(Apex, Direction, Length, HalfAngleDegrees, Color, Duration = 0, Segments = 24)` | Cone (`AppendConeWireframe`), rim on the sphere of radius `Length`. Half angle clamped to `[0, 180]` — callers that need the spot-light limit clamp themselves (the spot gizmo clamps to 89° like `RenderSnapshotBuilder`). |
| `DrawDebugCylinder(Start, End, Radius, Color, Duration = 0, Segments = 24)` | Cylinder between the centres of its caps. |
| `DrawDebugCapsule(Center, HalfHeight, Radius, Rotation, Color, Duration = 0, Segments = 24)` | Capsule along its local Y; `HalfHeight` is half of the cylindrical part (Jolt convention). |
| `DrawDebugAxes(Location, Rotation, Size = 1, Duration = 0)` | Local X/Y/Z as red/green/blue lines. |
| `DrawDebugRaycast(const RaycastHitInfo& Hit, Duration = 0)` | Trace green up to the hit, red past it (all red on a miss), hit point + normal in yellow. |
| `ClearPersistentDraws()` | Drops every draw still waiting out its duration. |
| `EmitPersistentDraws(float DeltaTime)` | C++ only — called once per frame by `RenderSnapshotBuilder`; appends live persistent draws to the frame buffers and ages them. |
| `GetFrameLineBuffer()` / `GetFramePointBuffer()` | C++ only — the raw per-frame buffers, for bulk packers (`PhysicsWorld`'s Jolt wireframe/point renderers). |

A default-constructed adapter (e.g. one created from Python) is bound to no world and silently draws nothing.

**Puppet spawn** (`Gameplay/Puppet.h`, `PLU_FUNCTION(PyOverride)`):

| Function | Description |
|---|---|
| `virtual Vec3 Puppet::GetSpawnOffset() const` | Offset added to the `PlayerStart` location at spawn. Zero by default; `CharacterPuppet` returns `(0, CapsuleHalfHeight + CapsuleRadius, 0)`, so PlayerStart marks the floor rather than the capsule centre. (`CharacterPuppet::CheckGrounded` casts down from the object origin through `SceneWorld::ShootRaycastInDirection`, ignoring itself, `CapsuleHalfHeight + 0.1` m long — the collider is a cylinder, so its bottom sits `CapsuleHalfHeight` below the origin.) |

> Jolt ↔ GLM conversions (`ToJPH`, `ToGLM`, …) live in `PluEngine/Physics/PhysicsUtils.h` — see the section above. Not in `PluUtils.h`: including Jolt from a public PluCore header would pull it into every engine module.
> `JoltShapeExtractor` (`Physics/JoltShapeExtractor.h`) has `protected static` helpers
> `ExtractTriangles` and `JoltToGlm` — reachable only by inheriting, not as free API.

## Reflection — `PluEngine/Reflection/` (`namespace Plu`)

> Większość API reflection jest *generowana* (`*.generated.h`, makra `REFLECTION_BODY_*`,
> `GetStaticClass()`) — patrz `REFLECTION.md`. Poniżej tylko ręczne helpery do użycia w kodzie.

**`TypeRegistry`** (`ReflectionBase.h`) — globalny rejestr typów (singleton):

| Funkcja | Opis |
|---|---|
| `TypeRegistry::GetInstance()` | Wskaźnik na globalny rejestr. |
| `registry->GetTypeOfName(const String&)` | `TypeInfo*` po nazwie typu (lub `nullptr`). |
| `registry->GetTypeMap()` | Mapa wszystkich zarejestrowanych typów. |
| `registry->GetEnumByT<T>()` | `EnumInfo*` dla enuma `T`. |
| `registry->GetObjectManager()` / `GetAssetManager()` | Dostęp do managerów z poziomu reflection. |
| `registry->AddType(TypeInfo*)` / `AddEnum<T>(EnumInfo*)` | Rejestracja (zwykle wołane przez kod generowany). |
| `registry->serializeForTypeInfo` / `deserializeForTypeInfo` | Hooks (`std::function`) that `TypeSerializer<T>` falls back to for a reflected struct/class `T` with no specialization of its own — e.g. a `ParticleClass` field inside a component. PluCore cannot call `TypeSerializer<TypeInfo*>` from `ReflectionBase.h`, so `Application::EngineInit` installs them for the editor and the runtime alike (the editor-only `editorControlForTypeInfo` is set in `PluEditor::OnInit`). Without them such fields log "NO TYPE (DE)SERIALIZATION". `deserializeForTypeInfo(dc, json, type, instance)` fills the existing field in place (`TypeSerializer<TypeInfo*>::Deserialize` 4-argument overload) — it must never construct a new object, the caller has nowhere to put it. |

**`TypeInfo`** (`ReflectionBase.h`) — opis pojedynczego typu:

| Funkcja | Opis |
|---|---|
| `void* Construct() const` | Tworzy instancję typu (asercja gdy `Abstract`). |
| `IPropertyInfo* FindProperty(const String&)` | Property po nazwie — hashed lookup across the whole inheritance chain, built lazily and rebuilt whenever any type gains or clears properties. |
| `PropertyInfo* GetTypeUuidProp() const` | Property z UUID typu (always a C++ property). |
| `void ClearProperties()` | Deletes the type's own properties and invalidates every flattened lookup. Used when a Python class is reloaded. |
| `bool IsChildOf(TypeInfo*)` | Czy bezpośredni typ bazowy. |
| `bool IsDerivedOf(TypeInfo*)` | Czy dziedziczy (pełny łańcuch). |
| `bool IsDerivedOfOrSame(TypeInfo*)` | Jak wyżej lub ten sam typ. |
| `nlohmann::json SerializeToJSON(void* obj) const` | Serializuje instancję do JSON. |
| `void* DeSerializeFromJSON(DeserializationContext*, const json&) const` | Tworzy instancję z JSON. |

**Kopiowanie obiektu bez JSON-a** (`ReflectionBase.h`):

| Funkcja | Opis |
|---|---|
| `void CopyReflectedProperties(TypeInfo* type, const void* src, void* dst)` | Kopiuje wszystkie reflektowane właściwości (własne i odziedziczone) pole po polu. Robi to samo co serializacja+deserializacja, ale bez budowy DOM-u JSON, alokacji kluczy i lookupów po nazwie — używane do duplikowania obiektów sceny (PIE). Wskaźniki kopiują się **płytko**: dla uchwytów assetów (`TUsePointer<StaticMesh>`, …) i `TClassPointer` to jest poprawne. Gdyby powstała właściwość wskazująca na **inny obiekt tej samej sceny**, wymagałaby przemapowania na odpowiednik w kopii — dziś takiej nie ma. |
| `PropertyInfo::CopyPtr` | Typowane przypisanie pola, emitowane przez generator. No-op dla typów bez copy-assignment (generator zabezpiecza `if constexpr`). |

**`IPropertyInfo`** (`ReflectionBase.h`) — common interface of a reflected property, whatever stores it. `TypeInfo::Properties` holds these. Every operation takes the **object**, not the address of the value:

| Function | Description |
|---|---|
| `JSON Serialize(void* obj) const` | Value as JSON. A discarded JSON (`JSON(JSON::value_t::discarded)`) means "nothing to save" — `TypeSerializer<TypeInfo*>` then leaves the field out. |
| `void Deserialize(DeserializationContext*, const JSON&, void* obj) const` | Writes the value into the object. |
| `bool EditorControl(void* obj, const String& label, TypeInfo* ownerType) const` | Draws the editor control; returns whether the value changed. `ownerType` = the type being edited (most derived). |
| `void Copy(const void* src, void* dst) const` | Value copy for `CopyReflectedProperties`. |
| `void* GetPtr(void* obj) const` | Address of the value inside the object, or **nullptr** when it is not addressable (Python properties) — null-check it. |

- **`PropertyInfo`** — a C++ `PLU_PROPERTY`, emitted by the generator: field at `PropertyOffset`, `TypeSerializer<T>` function pointers, optional `GetterPtr`/`SetterPtr` (the editor edits a scratch copy through them; serialization and copy go straight to the field), `UuidForClass` (asset/object picker in the editor).
- **`PythonPropertyInfo`** — a `PluEngine.Property` from a Python class body, collected by `RegisterPluClass` (`GatherPythonProperties`): `Descriptor`, `ValueType`, `Tooltip`, `Min`/`Max`. Reads and writes the value through the Python attribute (`getattr`/`setattr` + the `PrimitiveTypeInfo` of the value type), so a getter/setter declared on the `PluEngine.Property` runs for the editor, serialization and copy too.

**`EnumInfo`** — `void AddValue(String name, UInt64 value)`; pola `EnumValues`, `EnumIntSize`.

**`TClassPointer<T>`** (`ClassPointer.h`) — typebezpieczna referencja na klasę (`TypeInfo*` z gwarancją, że dziedziczy po `T`):

| Funkcja | Opis |
|---|---|
| `TypeInfo* GetRawType() const` | Wskazywany typ. |
| `TypeInfo* GetTType() const` | `T::GetStaticClass()`. |
| `operator TypeInfo*()` | Niejawna konwersja do `TypeInfo*`. |

Serialized as the class name; an unset pointer round-trips as `null`. Deserializing a class that no
longer exists or no longer derives from `T` logs a warning and keeps the field's default. In the
editor the field shows a combo whose popup is the `TypeTree` picker below.

**Reflection editor widgets** (PluCore, editor build only — `PLU_ENGINE_EDITOR_BUILD`):

| Function | File | Description |
|---|---|---|
| `bool ImGuiWidgets::TypeTree(TypeInfo* root, TypeInfo** output, const char* confirmLabel = nullptr)` | `PluEngine/Core/Widgets/TypeTree.h` | Type picker: search box + tree of `root` and every reflected type derived from it (abstract types shown dimmed, not pickable), descendant counts, a refresh button that picks up newly registered Python classes. A click stores the type in `*output`; returns `true` when the pick is confirmed (the `confirmLabel` footer button, a double-click, or a click on the current selection). The hierarchy is cached across calls. |
| `bool ClassPointerEditorControl(TypeInfo** type, TypeInfo* baseType, const String& name)` | `PluEngine/Core/Reflection/TypeTraits.h` | Combo with a `TypeTree` popup rooted at `baseType` — what `TypeSerializer<TClassPointer<T>>::EditorControl` draws. Writes `*type` and returns `true` only on a confirmed change. |

**Inne:**

| Funkcja | Opis |
|---|---|
| `void RegisterPluClass(pybind11::type)` | Rejestruje klasę zdefiniowaną w Pythonie (`PLU_FUNCTION`). |
| `template<typename T> T FromString(const String&)` | Konwersja string → `T`; działa dla każdego `PLU_ENUM` (po nazwie wartości). |
| `TUsePointer<T> UserFromPython(T* raw)` | `PluEngine/Scripting/PythonPointers.h`. Rebuilds a `TUsePointer` from a raw engine object Python handed over (via its handle and `TypeRegistry::GetObjectManager()`); null for null or a dead object. Generated bindings use it for `TUsePointer<T : EngineObject>` parameters — Python sees them as `T*`, and PyOverride trampolines pass Python `.GetRaw()`. `TOwningPointer` parameters of non-asset types are still not bound. |

## Serialization — `PluEngine/Reflection/TypeTraits.h` (`namespace Plu`)

Punkt rozszerzeń serializacji/edytora to szablon **`TypeSerializer<T>`** z trzema statycznymi metodami:

```cpp
static nlohmann::json Serialize(void* data);
static void Deserialize(DeserializationContext*, const nlohmann::json&, void* out);
static bool EditorControl(void* value, const String& name);   // widget ImGui, zwraca czy zmieniono
```

Gotowe specjalizacje (działają out-of-the-box dla pól `PLU_PROPERTY`):

- **Liczby:** `int`, `bool`, `Int8/16/64`, `UInt8/16/32/64`, `float`, `double`
- **Stringi/ścieżki:** `String`, `StringW`, `Path`, `PathW`
- **Engine:** `PluUUID`, `TypeInfo*`, enumy (przez wartość-nazwę, w `ReflectionBase.h`)
- **Kontenery / wskaźniki:** `DynamicArray<T>`, `TUsePointer<T>`, `TOwningPointer<T>`, `TClassPointer<T>`
- **Matematyka:** `glm::vec2/3/4`, `glm::ivec2/3/4` (JSON array of ints, axis-coloured `DragInt`s in the editor), `glm::uvec2/3/4` (JSON array of unsigned ints, axis-coloured U32 drags clamped at 0), `glm::quat`

Dla nowego typu, który ma być serializowalny/edytowalny, dopisz specjalizację `TypeSerializer<TwójTyp>`.

**Strings and paths directly in `JSON`** — `PluEngine/Core/JsonStrings.h` (included by `PluTypes.h`): `nlohmann::adl_serializer` specializations for `String`, `StringW`, `Path` and `PathW`, so no `CStr()` / `get<std::string>().c_str()` is needed. All four are stored as UTF-8 JSON strings; reading a non-string throws `JSON::type_error`.

```cpp
json["name"] = name;                             // String, StringW, Path or PathW
String name = json["name"].get<String>();
PathW path = json.value("path", PathW());        // default when the key is missing
```

**Pomocnicze (free / static, `PLU_API`):**

| Funkcja | Opis |
|---|---|
| `bool TUsePointerAssetUI(void* value, String name, TypeInfo*)` | Widget ImGui do wyboru assetu pod `TUsePointer`. |
| `bool UUIDForAssetUI(void* value, String name, TypeInfo*, PropertyInfo*)` | Widget ImGui dla property typu `PluUUID` wskazującego asset. |
| `TypeSerializer<TypeInfo*>::SerializeFields(TypeInfo*, void*)` | Serializuje wszystkie `PLU_PROPERTY` typu do JSON. |
| `const char* TypeSerializer<TypeInfo*>::FieldName(const JSON& field)` | Reads the `"name"` of one entry of a serialized `"fields"` array without copying it out of the DOM. Returns `nullptr` for a malformed entry, which `FindProperty` turns into a skipped field instead of a throw. Used by both `Deserialize` overloads — a scene load does this once per field per object. |

`struct DeserializationContext { TUsePointer<EngineAssetManager> assetManager; TUsePointer<SceneManager> scenesManager; }` — przekazywany do deserializacji, żeby rozwiązywać referencje na assety/sceny.

## Python math bindings — `PluEngine/Python/PythonMath.h` (`namespace Plu`)

| Funkcja | Opis |
|---|---|
| `void RegisterMathTypes(pybind11::module_& module)` | Registers `Vec2/3/4`, `IVec2/3/4`, `UVec2/3/4`, `Quaternion` and `Matrix4` as pybind11 classes. `UVec*` have no unary minus and reject negative Python ints (TypeError); binary `-` wraps like C++ unsigned. Called by the generated `PluEngineBindings.cpp` as the first statement of the module — pybind11 resolves parameter types, return types and default arguments at `.def()` time, so nothing using a math type may be registered before it. |

Hand-written bindings, implemented in `LibEngine/PluScripting/src/PythonMath.cpp` — the reflection
generator does **not** produce them and no longer converts math types to tuples. Adding a type here
means updating `CPP_TO_PY_TYPE`, `MATH_TYPE_NAMES` and `MATH_VECTOR_STUBS` in
`ReflectionGeneratorRegex.py` so the `.pyi` stubs keep up. Details and gotchas: `REFLECTION.md`,
section "Math types in Python".

Python-side surface: constructors (`Vec3()` is zeroed, `Matrix4()` is identity, `Quaternion()` is
identity), `.x/.y/.z/.w`, indexing, iteration, comparison, arithmetic, and `Length`,
`LengthSquared`, `Normalized`, `Dot`, `Distance`, `Lerp`, `Cross` (Vec3). Tuples and lists convert
implicitly, so scripts written against the old tuple bindings keep working.

## Embedded engine Python — `PluEngine/Scripting/EmbeddedPython.h` (`namespace Plu`)

The engine's own Python code is plain `.py` files in `LibEngine/PluScripting/python/`, compiled into
PluScripting as byte arrays by `cmake/PluEmbedPython.cmake` (any `*.py` there is picked up). No path
at runtime, nothing to copy into a distribution, no PyArmor pass. Put engine-side Python here, not in
a `pybind11::exec(R"(...)")` string.

| Function | Description |
|---|---|
| `pybind11::dict ExecEmbeddedPython(const char* name, const char* moduleName)` | Runs the embedded `<name>.py` in a fresh namespace with `__name__ = moduleName` and returns it. Tracebacks show `PluScripting/python/<name>.py`. Throws on a Python error or an unknown name. |
| `void InstallPythonUtils(pybind11::module_& module)` | Copies everything in `__all__` of `PluEngineUtils.py` into the `PluEngine` module. Called last by the generated `PluEngineBindings.cpp`. That file runs *during* the `PluEngine` module init, so it must not `import PluEngine` at module level. Its stubs are the hand-written `PluEngineUtils.pyi`, which the generator appends to `PluEngine.pyi`. |
| `void RedirectPythonOutputToLog()` | `sys.stdout`/`sys.stderr` → engine log (`PluLogRedirect.py`). Called once by `EditorPythonManager` / `RuntimePythonRunner` after `Py_Initialize`. |

**`PluEngine.Property`** (`PluEngineUtils.py`) — a reflected field of a Python engine class, declared in the class body: `Range = PluEngine.Property(25.0, "Tooltip", Min=0.0)`. Args: `Default` (required, not `None`), `Tooltip`, `Type` (defaults to `type(Default)`; assignments convert to it), `Min`/`Max`, `Getter`/`Setter`. Accessors attach like the builtin `property` — `@Range.setter` / `@Range.getter` on a function that **reuses the property's name** (another name raises `TypeError` at class creation). The Property still stores the value; accessors are hooks around it:

| Accessor | Signature | Behaviour |
|---|---|---|
| setter | `(self, value) -> None \| value` | `value` already converted **and already stored** — reading the property inside the setter gives the new value. `None` = keep it, anything else is stored instead (e.g. clamped). Raise to reject: the previous value is restored. Never assign the same property inside it (recursion). |
| getter | `(self, stored) -> value` | Gets the stored value, returns what is read (converted to `Type`). |

The setter runs on every assignment — scripts, editor edits, scene load, PIE copy — but not for the initial `Default`. Decorating returns a copy, so `@Base.Range.setter` in a subclass leaves the base class alone.

## Nazwy obiektów w scenie — `PluEngine/GameObject/GameObject.h`, `PluEngine/Scenes/SceneWorld.h`

| Funkcja | Opis |
|---|---|
| `const String& GameObject::GetObjectName()` | Trwała nazwa obiektu w scenie. Pusta tylko dla obiektów utworzonych z pominięciem `SpawnGameObject`. |
| `void GameObject::SetObjectName(const String&)` | Zmiana nazwy (Structure panel; nie wymusza unikalności). |
| `String SceneWorld::MakeDefaultObjectName(TClassPointer<GameObject>)` | `TypeName` + **najniższy wolny** indeks w tej scenie (`Cube0`, `Cube1`, …). Woła się automatycznie w `SpawnGameObject`. |
| `TUsePointer<GameObject> SceneWorld::SpawnGameObjectUnnamed(TClassPointer<GameObject>)` | Spawn **bez** domyślnej nazwy — wołający musi ją nadać sam. `MakeDefaultObjectName` przechodzi po całej scenie, więc spawn N obiektów to O(n²); przy wczytywaniu z JSON-a wynik i tak nadpisuje deserializacja. Używaj tylko tam, gdzie nazwa jest ustawiana zaraz po spawnie. |
| `String SceneWorld::MakeDefaultObjectNameFromBase(const String& base)` | To samo, ale dla dowolnego prefiksu zamiast `TypeName` — dla nazw nadanych ręcznie (duplikat `Tree3` → `Tree4`). |
| `bool SceneWorld::IsObjectNameTaken(const String&)` | Czy nazwa jest już zajęta (łącznie z pending spawns). |

`mObjectName` jest `PLU_PROPERTY`, więc trafia do JSON-a sceny i przeżywa PIE oraz restart edytora.
**Nie mylić z `EngineObject::GetDisplayName()`** — tamto to `TypeName` + procesowe short-term ID, które
rośnie przez całą sesję (stąd „wygórowane" numerki) i nadaje się tylko do logów. Sceny zapisane przed
wprowadzeniem nazw wczytują się bez zmian: brak pola w JSON-ie = zostaje domyślna nazwa ze spawnu.

## Odtwarzanie obiektów sceny — `PluEngine/Scenes/SceneWorld.h`, `PluEngine/Scenes/SceneManager.h`

| Funkcja | Opis |
|---|---|
| `TUsePointer<GameObject> SceneWorld::SpawnGameObjectWithUuid(TClassPointer<GameObject>, PluUUID)` | Spawn z **podanym** UUID (bez domyślnej nazwy). Dla ścieżek odtwarzających obiekt z zachowaniem tożsamości: UUID jest kluczem w `mGameObjects`, w mapach renderable'i i w attachmentach zapisanych jako `parentUuid`. Nie da się tego zrobić po spawnie — UUID musi istnieć przed `OnSetupComponents`. Zajęty UUID = warning i losowy w zamian. |
| `void SceneWorld::FlushPendingDestroys()` | Natychmiast wykonuje odroczoną kolejkę `DeleteGameObject`. Potrzebne, gdy obiekt kasujesz i odtwarzasz **z tym samym UUID** w jednej operacji. Nie wołać z wnętrza ticka (asercja). |
| `void SceneManager::LoadGameObjectFromJSON(TUsePointer<SceneWorld>, JSON)` | Wczytuje jeden obiekt (z komponentami i attachmentem) do żywej sceny. Honoruje `j["uuid"]`, jeśli jest — ścieżki chcące **nowy** obiekt (Duplicate w Structure panelu) nadpisują to pole świeżym UUID-em przed wołaniem. |
| `TOwningPointer<SceneWorld> SceneManager::CreatePreviewWorld()` / `void SceneManager::DestroyPreviewWorld(TOwningPointer<SceneWorld>&)` (editor-only) | A world owned by one viewport (with a directional light, its own `PhysicsWorld`), independent of `GetCurrentWorld()`. Not ticked. Used by `StaticMeshViewport`. |
| `void SceneManager::RequestCameraRender(const TUsePointer<SceneWorld>&, const CameraView&, PluUUIDType renderTarget)` | Renders a given world from a given view this frame. Editor viewports pass `IEditorViewport::GetCameraState().View`, which is valid also when another viewport holds the camera. |
| `TUsePointer<SceneWorld> SceneManager::GetPlayedOrEditedWorld()` (editor-only) | The PIE world, else the edited scene; never an overlay. |
| `void SceneManager::ReloadPythonInstances(const DynamicArray<String>& typeNames)` (editor-only) | Hot reload skryptów: odtwarza wszystkie żywe instancje podanych klas Pythona z nowo zaimportowanych klas. `GameObject` leci cały (serializacja → destroy → spawn z tym samym UUID), `GameObjectComponent` wymieniany w miejscu na właścicielu. Zachowuje `PLU_PROPERTY`, nazwę, transform, UUID i attachmenty w obie strony; **nie** zachowuje atrybutów instancji Pythona (`self.x = ...`). Odmawia działania w PIE. |

Wołającym jest `SceneViewport` — kolejkuje nazwy z eventu `"NewPythonType"`
(`TypeRegistry::TypeRegistryEventDispatcher`) i przetwarza je raz na klatkę w `OnUpdate`. Nie rób tego
z samego handlera: event leci ze środka `RegisterPluClass`, czyli w trakcie `RunProjectScripts`, gdy
pozostałe moduły projektu są już wyrzucone z `sys.modules` i jeszcze nie zaimportowane.

## ImGui widgets — `PluEngine/Core/Widgets/`

In `PluCore` (namespace `Plu::ImGuiWidgets`), usable from every engine module and the editor (not gated
on `PLU_ENGINE_EDITOR_BUILD`, unlike `TypeTree`). Reach for these before hand-rolling the same thing
with raw ImGui — they exist because the pattern was copy-pasted across panels. Widgets that draw icons
need the editor font (Font Awesome merged in); in the runtime the glyphs fall back to `?`.

| Function | File | Description |
|---|---|---|
| `bool ImGuiWidgets::Combo(label, Int32* currentIndex, const DynamicArray<T>& items, getLabel, const char* noneLabel = nullptr, ImGuiComboFlags flags = 0, const char* emptyPreview = nullptr)` | `Combo.h` | Combo over a `DynamicArray`, picked by index (`-1` / out of range = nothing selected). `getLabel(const T&)` returns `const char*` or `String` (a temporary is fine). `noneLabel` adds a leading entry that sets the index to `-1` and is the preview while nothing is selected; `emptyPreview` sets that preview without adding an entry (e.g. `"No collision"` when there is nothing to reset to). Items are ID-scoped by index, so duplicate labels work. Returns `true` when the selection changes. Overload without `getLabel` for arrays of `String` / `const char*`. |
| `bool ImGuiWidgets::ComboValue(label, T* value, const DynamicArray<T>& items, getLabel, const char* noneLabel = nullptr, ImGuiComboFlags flags = 0, const char* emptyPreview = nullptr)` | `Combo.h` | Same, picked by value: the current item is the first one `== *value`, a pick copies it into `*value`, the `noneLabel` entry resets `*value` to `T{}`. A value not in `items` shows `emptyPreview` / `noneLabel` as the preview. A label getter returning `.CStr()` of a temporary dangles — return the `String` itself instead. Overload without `getLabel` for `String` / `const char*` arrays. |

```cpp
ImGuiWidgets::ComboValue("Socket", &socketName, component->GetAttachPoints(), "(none)");
ImGuiWidgets::Combo("Attach to", &index, components,
                    [](const TUsePointer<WorldComponent>& c) { return c->GetComponentName(); });
```

| Function | File | Description |
|---|---|---|
| `bool SearchBar(const char* id, ImGuiTextFilter* filter, const char* hint = "Search...", float width = -FLT_MIN)` | `SearchBar.h` | Search field over an `ImGuiTextFilter` (case-insensitive, `a,b` = either, `-a` = exclude): magnifier on the left, clear button on the right while there is text, Ctrl+F focuses it while its window has focus. Rebuilds the filter itself; `width` as in `SetNextItemWidth`. Returns `true` when the text changes. Filter rows with `filter.PassFilter(name)`. |
| `bool PopupSearchBar(ImGuiTextFilter* filter, const char* hint = "Search...", float width = -FLT_MIN)` | `SearchBar.h` | `SearchBar` for the top of a popup / combo dropdown: clears the filter and takes keyboard focus when the popup appears. Used by every searchable reflection combo (enums, asset/object pickers, `BoneRef`) and the node palette. |
| `bool DragVector(const char* label, float* values, int components, float speed = 0.1f, float min = 0, float max = 0, const char* format = "%.3f", ImGuiSliderFlags flags = 0)` | `DragVector.h` | 1–4 `DragFloat`s on one line, each marked with its axis colour (bar on the left edge: X red, Y green, Z blue, W grey). `min == max` = unclamped. What every reflected `Vec2/Vec3/Vec4` (non-colour) and `Quaternion` (as Euler degrees) draws, plus the transform rows of the details panels. Wrappers `DragVec2/3/4(label, Vec*, ...)`. Integer overload `DragVector(label, int* values, components, float speed = 1, int min = 0, int max = 0, format = "%d", flags)` (`DragInt` per component) with wrappers `DragIVec2/3/4(label, IVec*, ...)` — what reflected `IVec2/3/4` draw. Unsigned overload `DragVector(label, UInt32* values, components, float speed = 1, UInt32 min = 0, UInt32 max = 0, format = "%u", flags)` (`DragScalar` U32 per component; `min == max` clamps to `[0, UINT32_MAX]` instead of leaving it unbounded, because ImGui wraps an unbounded unsigned drag below zero) with wrappers `DragUVec2/3/4(label, UVec*, ...)` — what reflected `UVec2/3/4` draw. |
| `bool IconButton(const char* label, const ImVec2& size = {}, const char* tooltip = nullptr, EIconButtonTone tone = Neutral)` | `Buttons.h` | Frameless button: transparent until hovered. `EIconButtonTone::Danger` hovers red (close/delete). For toolbar / title-bar icon clusters and controls over a viewport image. Text colour is the caller's (`PushStyleColor(ImGuiCol_Text, ...)`). |
| `bool ToggleButton(const char* label, bool active, const ImVec2& size = {}, const char* tooltip = nullptr)` / `SmallToggleButton(label, active, tooltip)` | `Buttons.h` | Button filled with the theme accent while `active` — tool pickers (gizmo move/rotate/scale). Returns `true` on click; flipping the state is the caller's job. The small variant matches `SmallButton`. |
| `bool PrimaryButton(const char* label, const ImVec2& size = {})` | `Buttons.h` | Accent-filled button for the main action of a dialog (Save All, Open, Create). |
| `ImVec4 GetAccentColor()` / `GetAccentColorHovered()` / `GetAccentColorActive()` | `Buttons.h` | The theme accent (`ImGuiCol_CheckMark`) and its hover/press variants, for custom widgets that fill with it. |
| `struct InlineRenameState { char Buffer[128]; bool FocusPending; void Begin(const char* currentName); }` + `bool InlineRenameField(InlineRenameState*, const char* id = "##rename")` | `InlineRename.h` | Rename in place of a list row. The panel keeps one state plus "which row is being renamed"; `Begin` copies the name and focuses the field on its next draw. Draw `InlineRenameField` instead of the row while renaming; it returns `true` when editing ends (Enter / click outside / Esc — Esc restores the old text, so a commit that ignores unchanged names writes nothing). Used by Structure, Animation Graph Variables, Particle Emitters/Parameters. |
| `void TextCentered(const char* text)` / `void TextCenteredBoth(const char* text)` | `Text.h` | Text centred horizontally (both: and vertically) in the content region left from the cursor. |
| `void EmptyState(const char* text, const char* icon = nullptr)` | `Text.h` | Placeholder for a panel with nothing to show ("No ParticleSystem asset loaded"): dimmed, wrapped text centred in the remaining region with an optional large icon above. Draw it instead of the panel's content. |

## Editor — `Editor/Utils/`

| Funkcja | Plik | Opis |
|---|---|---|
| `void DrawMoveToWindowMenu(currentWindowID, kindFilter, newWindowTitle, onMove)` | `EditorWindows/EditorWindowMoveMenu.h` | Podmenu „Move To Window" — „Move to New Window" + lista istniejących okien (bez bieżącego i bez `SinglePanel`, które są jednomiejscowe). Wołaj zaraz po `ImGui::Begin()` w `BeginPopupContextItem()` — ImGui ustawia wtedy „last item" na tab docka, czyli to jest dokładnie PPM na tabie. `onMove` dostaje docelowy `windowID`, już utworzony przy wyborze nowego okna. |
| `String StripImGuiIDFromName(const String& imguiName)` | `EditorWindows/EditorWindowsManager.h` | Ucina id ImGui z nazwy okna (`"Details##SceneViewport"` → `"Details"`, `"###Id"` → `"Id"`). Używaj wszędzie, gdzie nazwa okna ImGui trafia do paska tytułu okna systemowego. |
| `void DrawWindowControls(const TUsePointer<IWindow>& window, ImVec2 buttonDimensions)` | `EditorInterface.h` | Klaster minimalizuj/maksymalizuj/zamknij paska tytułu. Zamknięcie okna 0 idzie przez `OnRequestedWindowClose` (potwierdzenie niezapisanych assetów), okna wtórnego przez `EditorWindowsManager::CloseEditorWindow`. |
| `Matrix4 GetEditorCameraViewMatrix(ICamera*)` / `Matrix4 GetEditorCameraProjectionMatrix(ICamera*, float aspect)` / `Matrix4 GetEditorCameraProjectionMatrix(const CameraOptions&, float aspect)` | `GizmoUtils.h` | View / projection of a viewport camera (location + Euler degrees; perspective or orthographic per `CameraOptions`, `kCameraNearClip`/`kCameraFarClip`), the old renderer's convention, GL clip space as ImGuizmo expects. For gizmos and overlays over a viewport rectangle of the given aspect; `nullptr` camera = identity view, 45° perspective. |
| `float DrawAttachPointMarker(ImDrawList*, const Matrix4& world, float axisLength, bool selected, const std::function<bool(const Vec3&, ImVec2&)>& project, ImVec2 mouse)` | `AttachPointOverlay.h` | Rysuje marker attach pointa szkieletu (romb + kikuty osi RGB pokazujące rotację) w podglądzie 3D. `project` mapuje świat→piksele (`false` = za kamerą). Zwraca kwadrat odległości kursora od markera (`FLT_MAX` poza ekranem) do klikania. |
| `void MarkSkeletonAssetDirty(TUsePointer<EngineAssetManager>, const Skeleton*)` | `AttachPointOverlay.h` | Brudzi asset Skeleton (po jego `Uuid`). **Do każdej edycji attach pointa zamiast `PanelChangedAsset()`** — SkeletalMesh trzyma szkielet tylko przez UUID, więc zabrudzenie assetu viewportu oznaczyłoby mesh i zmiana nigdy nie trafiłaby na dysk. |
| `void GenerateRandomLocations(DynamicArray<Vec3>* out, UInt32 count, const Vec3& min, const Vec3& max, UInt64 seed = RandomTransformSeedAuto)` | `RandomTransformUtils.h` | Losowe lokacje w prostopadłościanie `[min, max]`. |
| `void GenerateRandomRotations(DynamicArray<Vec3>* out, UInt32 count, const Vec3& min, const Vec3& max, UInt64 seed = RandomTransformSeedAuto)` | `RandomTransformUtils.h` | Losowe rotacje w **stopniach** (pitch=X, yaw=Y, roll=Z), per-oś z `[min, max]`. |
| `void GenerateRandomScales(DynamicArray<Vec3>* out, UInt32 count, const Vec3& min, const Vec3& max, UInt64 seed = RandomTransformSeedAuto)` | `RandomTransformUtils.h` | Losowe skale niejednorodne, per-oś z `[min, max]`. |
| `void GenerateRandomUniformScales(DynamicArray<Vec3>* out, UInt32 count, float min, float max, UInt64 seed = RandomTransformSeedAuto)` | `RandomTransformUtils.h` | Losowe skale jednorodne — jeden mnożnik z `[min, max]` na wszystkie osie. |

Wszystkie `GenerateRandom*` **czyszczą** tablicę wyjściową i wypełniają ją `count` wartościami
z przedziału domkniętego. `seed == RandomTransformSeedAuto` (`0`, wartość domyślna) → wynik
nie jest powtarzalny; każdy inny seed daje ten sam wynik przy tych samych argumentach.
`nullptr` w `out` jest ignorowany, odwrócone limity (`min > max`) są normalizowane.

---

## Particle system asset — `PluEngine/Effects/Particles/`, `PluEngine/AssetTypes/Curves/` (`namespace Plu`)

Particle rework: asset + node modules + parameters + loader, compiler + CPU executor, spawner component + render-thread simulation, sprite and ribbon renderers.

Example assets in `EngineAssets/Particles/` (constants `EngineAssets::PS_*`, textures `Particles/Textures/T_Particle_*`): `PS_MuzzleFlash` (one-shot, 3 emitters, `FlashTint` parameter), `PS_Tracer` (sprite + per-particle ribbon, `TracerColor` / `TracerSpeed` parameters), `PS_BulletImpact` (sparks with trails + Kill When Slow, sub-UV dust, flash; forward = surface normal), `PS_MagicTrail` (per-emitter ribbon — use Preview → Orbit; sparkle colour sampled from a gradient over Seed), `PS_SubUVShowcase` (numbered atlas by frame rate vs by lifetime), `PS_Fountain` (Math Multiply feeding a pin, Size By Speed, box mist), `PS_Snowfall` (18k particles, untextured soft discs).

| Helper | Purpose |
|---|---|
| `Curve` / `ColorGradient` (`Curves/Curve.h`) | Generic scalar curve / RGBA gradient. `Evaluate(t)`, `BakeLUT(inMin, inMax, out)` (64 samples, 128 for cubic), `SortKeys()`, `Curve::Constant/Ramp`, `ColorGradient::Constant`. Reflected structs, serialized by the generic serializer. |
| `ParticleSystem` (`ParticleSystem.h`) | Asset: `Emitters` (each a `ParticleEmitter : NodeGraph`) + `Parameters`. `AddEmitter`, `FindEmitter`, `FindParameter`, `AddParameterNode`, `ResolveParameterReferences` / `SyncParameterNodeNames` (call after load / before save). `CompileRevision` bumps on any graph or layout edit; `ParametersRevision` only on parameter layout changes — never for a value edit. |
| `ParticleParameterFactory::RegisterBuiltInTypes()` | Float/Integer/Boolean/Vec3/Color. Called from `Application::EngineInit()` — must stay there, not in the editor. |
| `ParticleParameter<T>` / `IParticleParameter` | User parameter; `CopyValueTo` (pin read), `GetFloatCount` / `WriteFloats` (flat per-spawner value block). |
| `ParticleParamFloat/Vec3/Color` (`ParticleParam.h`) | Authored module value: Constant / RandomRange / CurveOverSource. A data pin on the same property overrides it. `ParticleParamColor` has its own editor control (`ParticleParamColorEditorControl`, via `TypeSerializer<ParticleParamColor>`; JSON unchanged): mode combo, then a colour picker, Min/Max pickers, or gradient + source attribute. Color-type parameters (`ParticleParameter<Vec4>`) draw a picker too. |
| `ParticleModuleNode` (`Nodes/ParticleModuleNode.h`) | Base of emitter-graph nodes; `AddParticleInput/Output` (Flow "Particle"), `AddParamPin`. |
| `ParticleSystemAssetLoader` | Loader/saver; JSON: `parameters[]` + `emitters[]` (fields + nodes/links). |
| `ParticleSystemInstance` / `ParticleParameterStore` | Per-component live parameter values (asset defaults + gameplay overrides). `BindTo(system)` (cheap unless `ParametersRevision` moved), Python `SetFloat/SetInt/SetBool/SetVec3/SetColor` (+ getters, `HasParameter`, `GetParameterNames`), `WriteValueBlock`, editor `GetLiveInstances(systemUuid)`. Reach it via `ParticleSpawnerComponent::GetSystemInstance()`. Value edits: `MarkValueChanged()` only, never dirty the asset. |
| `ParticleSpawnerComponent` lifecycle | `ParticleSystemAsset`, `AutoActivate`, `AutoDestroyWhenFinished`, `Play` (restart) / `Deactivate` (soft) / `Stop` (hard clear) / `Pause` / `Resume`, `IsPlaying`, `IsFinished`, `GetAliveParticles`. No asset = legacy point spawner. |
| `SceneWorld::SpawnParticleSystem(asset, location, rotation, lifetime = 0)` | Fire-and-forget effect without a GameObject (Python too). Rotation in Euler degrees. `lifetime` > 0: after that many seconds the effect deactivates itself (soft — live particles finish); 0 = no limit. Returns an effect id (0 = no asset) for `DeactivateParticleSystem(id)` (soft) / `DestroyParticleSystem(id)` (hard); unknown or finished ids are ignored. Default parameters, does not move, destroyed on the render thread when finished — a looping effect without a lifetime lives until deactivated/destroyed or the world unloads. Main thread only. |
| `PushParticleSpawnCommand` / `PushParticleCommand` / `DrainParticleCommands` (`Render/RenderParticleCommands.h`) | Main -> render FIFO behind `SpawnParticleSystem` (exactly-once, outside the `TripleBuffer`). The spawn push attaches the compiled program only for a revision not sent yet. Drained by `Renderer::ProcessParticleCommands`. |
| `ReadParticleLiveness` / `PublishParticleLiveness` (`Render/RenderParticleLiveness.h`) | Render -> main spawner feedback (alive count, emitting emitters, monotonic `CompletedActivationVersion`). Always on, O(spawners). Main consumes it via `SceneWorld::UpdateParticleLiveness()`. |
| `Curve` / `ColorGradient` widgets (`Curves/Curve.h`) | `CurveEditorControl`, `GradientEditorControl` (draggable keys/stops, right-click add/remove, Interp combo, selected key fields; return true on change). The curve view has a stable scale: always at least [0, 1], grown in whole grid steps, labelled grid lines, frozen while a key is dragged, time/value tooltip on the key under the cursor, `DrawCurveThumbnail` / `DrawGradientThumbnail(w, h)` for node bodies. `TypeSerializer<Curve/ColorGradient>::EditorControl` routes here, so any reflected `Curve` property gets the widget. Keys live in normalised [0,1] time. |
| `ParticleSystemCompiler` (`ParticleSystemCompiler.h`) | **Main thread only.** `Compile(system, out)`, cached `GetCompiled(system)` (uuid + `CompileRevision`; the reference is valid until the next call), `Invalidate`. Walks each emitter's chain from the Output node backwards, calls `ParticleModuleNode::Compile(ctx)`. Folds constant pin subtrees via `EvaluateDataOutput` once; a direct Parameter/Attribute wire becomes an operand; a deeper expression reaching them warns and uses the authored value. |
| `ParticleCompileContext` | What `Compile()` writes into: `EmitSpawn/EmitUpdate`, `Require(column)`, `Constant/Random/BakeCurve/BakeGradient/AttributeOperand`, `ResolveFloat/Vec3/Color`, `ResolveFloatProperty/Vec3Property`, `ResolveConstantFloat/Int` (plain-number properties: rate, thresholds). |
| `CompiledParticleSystem` / `CompiledEmitter` (`CompiledParticleSystem.h`) | Flat program (ops, constants, curve LUTs, `ParameterLayout` + `ParameterDefaults`, `ParticleRenderParams` slots `Sprite` + `Ribbon`). 32 SoA columns max (`EParticleColumn`, `UsedAttributes` bit mask) — **all 32 are taken** (the last spare became `RotationRate`); a new per-particle value has to free a column, or derive from `Seed` like the random SubUV start frame (`HashSeed` with its own salt in the executor). `kParticleBlockSize = 4096`. |
| `ParticleBlockStorage` | SoA store (`AllocateRange`, `CompactDead`). Dense = swap-remove; Ordered (ribbon emitters) = stable compaction, `[0, Alive())` stays in spawn order, oldest first. Optional per-particle history (`History()`, `HistoryFloats()`) moved along on compaction — per-particle ribbon trails. Mode derived from the program: `ParticleProgramNeedsOrderedStorage` / `ParticleProgramHistorySamples` (`ParticleEmitterInstance.h`). |
| `ParticleBlockExecutor::RunSpawn / RunUpdate` | Blocks -> ops -> particles; operands resolved before the inner loop. Never calls the graph evaluator. `MulCurve` has an AVX2 gather path. |
| `ParticleEmitterInstance` | `SetProgram` (copies the program; restarts only if layout/cap changed), `Tick(ParticleTickParams)`, `Reset`, `ComputeBounds`, `SetProfileOps` + `GetOpTimings` (per-op time, also recorded to the Profiler as `Particles/<emitter>/<spawn|update> <i> <Op>`). |
| Scene gizmo (`SceneViewport::DrawSelectedParticleSpawnerGizmos`) | Selected asset spawner: per enabled emitter the spawn shape (point marker / sphere / oriented box / Cone sector, plus offset) and the launch cone of Init Velocity, read from the compiled program — the last `SpawnPosition` and the `SpawnVelocity` op — so it matches what the executor spawns. Legacy spawners keep the `ParticleClass` launch cone. |


## Utrzymanie

Ten plik jest dokumentacją ręczną — **nie jest generowany automatycznie**. Zasady:

1. Dodajesz nowy helper (wolna funkcja util, makro, statyczna metoda pomocnicza,
   konwerter) → dopisz go do odpowiedniej sekcji.
2. Zmieniasz sygnaturę / zachowanie istniejącego helpera → zaktualizuj wpis.
3. Usuwasz helper → usuń wpis.
4. Nowa kategoria helperów (np. osobny plik `*Utils.h`) → dodaj nową sekcję.
