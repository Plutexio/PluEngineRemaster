//
// Created by Plutex on 12/30/25.
//

#include "PluEngine/Core/Objects/EngineObjectManager.h"

#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Timer.h"
#include "PluSTL/Pointers/ThreadObjectCreation.h"

using namespace Plu;

EngineObjectManager::EngineObjectManager()
{
	PLU_CORE_WARN("ObjectManager created");
	mObjects.Reserve(1000);
}

EngineObjectManager::~EngineObjectManager()
{
	PLU_CORE_WARN("ObjectManager destroyed");
	Int64 numObjects = mObjects.Size();
	for (Int64 i = 0; i < numObjects; ++i) {
		mObjects[i] = nullptr;
	}
	mObjects.Clear();
}

DynamicArray<String> EngineObjectManager::GetObjectNames(UInt32 numElements)
{
	// Use-only reader (any thread): observe each slot through a TUsePointer so the
	// deref never goes through the owning operator-> (which asserts owner-thread).
	std::shared_lock lock(mMutex);
	DynamicArray<String> names;
	UInt32 numObjects = mObjects.Size();
	UInt64 nullptrIds = 0;
	for (UInt32 i = 0; i < numElements && i < numObjects; ++i) {
		if (!mObjects[i]) {
			names.PushBack("nullptr" + String::FromInt(nullptrIds));
			nullptrIds++;
			continue;
		}
		TUsePointer<EngineObject> use(mObjects[i]);
		names.PushBack(use->GetDisplayName());
	}
	return names;
}

UInt32 EngineObjectManager::GetNumberOfObjects()
{
	std::shared_lock lock(mMutex);
	return mObjects.Size();
}

TUsePointer<EngineObject> EngineObjectManager::GetObjectOnIndex(UInt32 idx)
{
	// Returning an owning slot into a TUsePointer return type goes through the
	// owning->use converting ctor (weakCount only), so this is already use-only.
	std::shared_lock lock(mMutex);
	if (idx < mObjects.Size()) {
		try {
			return mObjects[idx];
		} catch (...) {
			PLU_CORE_ERROR("Couldn't get object at index {}", idx);
		}
	}
	return nullptr;
}

DynamicArray<EngineObjectHandle> EngineObjectManager::GetAllObjectsOfClass(TypeInfo* parent)
{
	// Slow editor-only sweep; main-thread-only (derefs owning pointers). shared_lock
	// guards the iteration against a concurrent writer reallocating the slot-map.
	CheckOwnerThread();
	std::shared_lock lock(mMutex);
	std::chrono::high_resolution_clock::time_point start = std::chrono::high_resolution_clock::now();
	DynamicArray<EngineObjectHandle> childObjs;
	//Let's fucking GO!
	for (const TOwningPointer<EngineObject>& obj : mObjects) {
		if (!obj) continue;
		// Observe through a use-pointer: the slot may be owned by another thread (e.g. a
		// render-owned Texture), so the owning operator-> would trip the affinity assert.
		TUsePointer<EngineObject> use(obj);
		TypeInfo* classOfObj = use->GetClass();
		if (classOfObj->IsDerivedOfOrSame(parent)) {
			childObjs.PushBack(*use->GetEngineObjectHandle());
		}
	}
	float time = std::chrono::duration<float>(std::chrono::high_resolution_clock::now() - start).count();
	PLU_CORE_INFO("Getting all objects of type: {} took {}", parent->TypeName.CStr(), time);
	return childObjs;
}

std::function<TOwningPointer<EngineObject>(pybind11::type)> EngineObjectManager::PythonObjectFactory;

UInt32 EngineObjectManager::AcquireSlotUnlocked()
{
	if (mFreeList.IsEmpty()) {
		const UInt32 slot = mObjects.Size();
		mObjects.PushBack(nullptr);
		mGenerations.PushBack(0);
		return slot;
	}
	const UInt32 slot = mFreeList.Back();
	mFreeList.PopBack();
	return slot;
}

void EngineObjectManager::InitObjectUnlocked(EngineObject& object, UInt32 slot)
{
	object.mHandle = EngineObjectHandle(slot, mGenerations[slot], false);
	object.mEventDispatcher = CreateOwning<EventDispatcher>();
	const String typeName = object.GetClass()->TypeName;
	if (mShortTermIDs.Contains(typeName))
	{
		mShortTermIDs[typeName]++;
	} else
	{
		mShortTermIDs[typeName] = 0;
	}
	object.mShortTermID = mShortTermIDs[typeName];
}

EngineObjectHandle EngineObjectManager::RegisterObject(TOwningPointer<EngineObject> created)
{
	std::unique_lock guard(mMutex);
	const UInt32 slot = AcquireSlotUnlocked();
	InitObjectUnlocked(*created, slot);
	const EngineObjectHandle handle = created->mHandle;
	mObjects[slot] = std::move(created);
	return handle;
}

EngineObjectHandle EngineObjectManager::RegisterObjectForThread(ThreadCreationLock& lock, TOwningPointer<EngineObject> created)
{
	PLU_PROFILE_SCOPE("EngineObjectManager::RegisterObjectForThread");

	UInt32 slot;
	EngineObjectHandle handle;
	{
		std::unique_lock guard(mMutex);
		slot = AcquireSlotUnlocked();
		InitObjectUnlocked(*created, slot);
		handle = created->mHandle;
	}

	// Runs after the lock has flipped the owner, so nobody can see an object this thread still
	// owns. From here on the owner may only be moved: it belongs to the target thread.
	lock.OnRelease([this, slot, owner = std::move(created)]() mutable {
		PLU_PROFILE_SCOPE("EngineObjectManager::PublishObject");
		std::unique_lock guard(mMutex);
		mObjects[slot] = std::move(owner);
	});
	return handle;
}

TUsePointer<EngineObject> EngineObjectManager::CreateObject(const TypeInfo *Class)
{
	PLU_CORE_ASSERT(!ThreadCreationLock::IsAnyOpenOnThisThread(),
		"CreateObject would publish an object this thread still owns: use CreateObjectForThread under a ThreadCreationLock")
	// Construct OUTSIDE the mutex — Construct()/Python instantiation may itself create
	// engine objects, and the slot-map mutex is non-recursive (see CreateObject<T>).
	TOwningPointer<EngineObject> created;
	if (Class->IsPythonType) {
		PLU_CORE_ASSERT(EngineObjectManager::PythonObjectFactory,
			"Python type requested but the scripting layer never installed its object factory")
		created = EngineObjectManager::PythonObjectFactory(Class->PythonType);
	} else {
		created = TOwningPointer(static_cast<EngineObject*>(Class->Construct()));
	}

	const TUsePointer<EngineObject> use(created);
	RegisterObject(std::move(created));
	return use;
}

TUsePointer<EngineObject> EngineObjectManager::CreateObjectForThread(ThreadCreationLock& lock, const TypeInfo* Class)
{
	PLU_CORE_ASSERT(lock.IsCurrent(), "CreateObjectForThread needs the calling thread's innermost open lock")
	if (Class->IsPythonType) {
		PLU_CORE_ASSERT(false, "Python objects cannot be created for another thread")
		return nullptr;
	}

	TOwningPointer<EngineObject> created(static_cast<EngineObject*>(Class->Construct()));
	const TUsePointer<EngineObject> use(created);
	RegisterObjectForThread(lock, std::move(created));
	return use;
}

void EngineObjectManager::DestroyObject(const EngineObjectHandle &handle)
{
	// Detach the slot under the lock, then drop the owning ref AFTER releasing it.
	// ~EngineObject may recursively destroy children (or otherwise re-enter the manager),
	// and std::shared_mutex is non-recursive — running the destructor while holding the
	// lock would deadlock/crash. Move the ref out, update bookkeeping, unlock, then let
	// `condemned` fall out of scope to run the (possibly recursive) destruction unlocked.
	TOwningPointer<EngineObject> condemned;
	{
		std::unique_lock lock(mMutex);
		if (!IsValidUnlocked(handle)) return;
		const Int32 id = handle.Index;
		condemned = std::move(mObjects[id]);
		mFreeList.PushBack(id);
		++mGenerations[id];
	}
	// lock released — destruction (and any re-entrant DestroyObject) is now safe.
}

bool EngineObjectManager::IsValidUnlocked(const EngineObjectHandle &handle) const
{
	return handle.Index < mObjects.Size() && mObjects[handle.Index] != nullptr && handle.Generation == mGenerations[handle.Index] && !handle.failed;
}

bool EngineObjectManager::IsValid(const EngineObjectHandle &handle)
{
	// Use-only reader: callable from any thread.
	std::shared_lock lock(mMutex);
	return IsValidUnlocked(handle);
}
