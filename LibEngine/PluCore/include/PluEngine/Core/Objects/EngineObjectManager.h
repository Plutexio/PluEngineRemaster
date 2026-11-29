//
// Created by Plutex on 12/30/25.
//

#ifndef PLUENGINE_ENGINEOBJECTMANAGER_H
#define PLUENGINE_ENGINEOBJECTMANAGER_H

#include "PluSTL/PluSTL_FWD.h"

#include "EngineObjectHandle.h"
#include "PluEngine/Core.h"
#include "PluBase/ThreadAffinity.h"

#include <mutex>
#include <shared_mutex>

namespace Plu
{
    struct TypeInfo;
    class EngineObject;
    class ThreadCreationLock;

    class PLUCORE_API EngineObjectManager
    {
        DynamicArray<TOwningPointer<EngineObject>> mObjects;
        DynamicArray<UInt32> mGenerations;
        DynamicArray<UInt32> mFreeList;
        HashMap<String, UInt32> mShortTermIDs;

        // Protects the slot-map (mObjects/mGenerations/mFreeList/mShortTermIDs) so it can
        // be mutated and read from any thread. Writers (CreateObject/DestroyObject) take
        // unique_lock; readers (GetObjectAs*, GetObjectOnIndex, GetObjectNames,
        // GetNumberOfObjects, IsValid) take shared_lock. Thread-affinity is enforced
        // per-object by the control block's owner token (an owning pointer may only be operated
        // on the thread that owns the object), not by confining the manager to the main thread —
        // render resources are legitimately created and owned on the render thread.
        //
        // A null slot that is not in mFreeList is reserved: its object exists, but the
        // ThreadCreationLock it was created under is still open. Every reader skips it.
        mutable std::shared_mutex mMutex;

        // Main-thread confinement for the few slow editor-introspection paths that still
        // assume it. Asserts in debug, compiles away in release. See ThreadAffinity.h.
        void CheckOwnerThread() const
        {
            PLU_CORE_ASSERT(IsOnMainThread(), "EngineObjectManager accessed off the main thread");
        }

        // Lock-free, thread-check-free validity probe. The caller must already hold the
        // appropriate lock (shared for readers, unique for writers). Avoids re-entering
        // mMutex from methods that already hold it.
        bool IsValidUnlocked(const EngineObjectHandle &handle) const;

        // Lock-free strong-ref getter. The caller must already hold mMutex (e.g. a writer
        // holding unique_lock that needs to hand back an owning pointer). Public
        // GetObjectAsOwner wraps this in a shared_lock.
        template<class T>
        Plu::TOwningPointer<T> GetObjectAsOwnerUnlocked(EngineObjectHandle handle);

        // Takes a free slot, or appends one, and leaves it null. The caller holds unique_lock.
        UInt32 AcquireSlotUnlocked();
        // Gives the object the slot's handle, its event dispatcher and its short-term id. The
        // calling thread owns the object, the caller holds unique_lock.
        void InitObjectUnlocked(EngineObject& object, UInt32 slot);

        // Puts a freshly constructed object into the slot-map at once, for the plain CreateObject.
        EngineObjectHandle RegisterObject(TOwningPointer<EngineObject> created);
        // Same, but the slot only gets the object when `lock` ends.
        EngineObjectHandle RegisterObjectForThread(ThreadCreationLock& lock, TOwningPointer<EngineObject> created);
    public:
        // Constructs an engine object from a Python class. Installed by the scripting layer at
        // startup (InstallPythonObjectFactory) — PluCore sits below it, so it holds the callback
        // rather than calling OwnerFromPython directly. Null in a build without scripting, where
        // TypeInfo::IsPythonType is never set either.
        static std::function<TOwningPointer<EngineObject>(pybind11::type)> PythonObjectFactory;

        EngineObjectManager();
        ~EngineObjectManager();

        DynamicArray<String> GetObjectNames(UInt32 numElements);
        UInt32 GetNumberOfObjects();
        TUsePointer<EngineObject> GetObjectOnIndex(UInt32 idx);

        //Refactor definition
        //SLOW!!!!!! DO NOT USE EVERY FRAME!!!! ITERATES THROUGH ALL OBJECTS AND CHECKS PARENTS!!! THOUSANDS OF OPERATIONS!!!
        DynamicArray<EngineObjectHandle> GetAllObjectsOfClass(TypeInfo* parent);

        template<class T, typename... Args>
        EngineObjectHandle CreateObject(Args&&... args);

        TUsePointer<EngineObject> CreateObject(const TypeInfo *Class);

        // CreateObject for an object that `lock`'s target thread will own; `lock` is the calling
        // thread's innermost open one. The returned pointer is for configuring the object before
        // the lock ends. Until then the object is invisible: its handle is not valid, and
        // destroying it does nothing. When the lock ends the object is published, owned by the
        // target. The manager must outlive every lock used here. A plain CreateObject under an
        // open lock asserts, because it would publish an object the worker still owns.
        template<class T, typename... Args>
        TUsePointer<T> CreateObjectForThread(ThreadCreationLock& lock, Args&&... args);

        // Python types assert and give null: constructing one needs the GIL and the main thread.
        TUsePointer<EngineObject> CreateObjectForThread(ThreadCreationLock& lock, const TypeInfo* Class);

        template<class T>
        Plu::TOwningPointer<T> GetObjectAsOwner(EngineObjectHandle handle);

        template<class T>
        Plu::TUsePointer<T> GetObjectAsUser(EngineObjectHandle handle);

        void DestroyObject(const EngineObjectHandle &handle);
        bool IsValid(const EngineObjectHandle &handle);
    };
}

#include "EngineObjectManager.inl"

#endif //PLUENGINE_ENGINEOBJECTMANAGER_H