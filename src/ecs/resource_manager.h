#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <typeindex>

#include "resource.h"
#include "resource_handle.h"

class Device;

/*
* Resource management class responsible for loading resource from disk,
* uploading and creating resources during runtime,
* handing out keys to resources and returning resources when key is searched,
* and managing resource lifetimes and reference counts and destroying them.
*/
class ResourceManager
{
public:
	void Init(const Device* device);

private:
	const Device* m_device;

	// struct representing handle to resource and current number of references to resource
	struct ResourceData
	{
		std::shared_ptr<Resource> resource;
		int refCount;
	};

	// two-level map sorting first by type then by id
	std::unordered_map<std::type_index, 
		std::unordered_map<std::string, ResourceData>> resources;

public:
	/*
	* Load resource from collection or from disk (signals ownership, returns handle, and increments reference counts)
	*/
	template <typename T>
	ResourceHandle<T> Load(const std::string& resourceId)
	{
		// first check cache to see if resource has already been loaded
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		auto it = typeResources.find(resourceId);

		if (it != typeResources.end())
		{
			it->second.refCount++;
			return ResourceHandle<T>(resourceId, this);
		}

		// otherwise load resource (from disk, etc.) and construct resource object
		auto resource = std::make_shared<T>(resourceId, m_device);

		if (!resource->Load()) // if loading failed fallback to null handle
		{
			return ResourceHandle<T>();
		}

		// resource successfully loaded, track it in resource manager
		typeResources.emplace(resourceId, ResourceData{ resource, 1 });

		return ResourceHandle<T>(resourceId, this);
	}

	/*
	* Upload runtime data to resource manager to construct a resource using resource's constructor
	*/
	template <typename T, typename... Args>
	ResourceHandle<T> Upload(const std::string& resourceId, Args&&... args)
	{
		// first check cache to see if resource has already been loaded
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		auto it = typeResources.find(resourceId);

		if (it != typeResources.end())
		{
			it->second.refCount++;
			return ResourceHandle<T>(resourceId, this);
		}

		// otherwise forward arguments to resource's constructor
		auto resource = std::make_shared<T>(resourceId, std::forward<Args>(args)...);

		// track newly uploaded resource in resource manager
		typeResources.emplace(resourceId, ResourceData{ resource, 1 });

		return ResourceHandle<T>(resourceId, this);
	}

	/*
	* Get resource from resource manager (assumes has already been loaded / pointer calling it is valid) 
	*/
	template <typename T>
	T* GetResource(const std::string& resourceId) const
	{
		// search for resource type map
		auto typeIt = resources.find(std::type_index(typeid(T)));
		if (typeIt == resources.end()) 
		{
			return nullptr;
		}
		const auto& typeResources = typeIt->second;

		// resource type map found now search for specific resource
		auto it = typeResources.find(resourceId);
		if (it != typeResources.end()) 
		{
			return static_cast<T*>(it->second.resource.get());
		}
		return nullptr;
	}

	/*
	* Looks for resource in collection and returns if it exists or not
	*/
	template <typename T>
	bool HasResource(const std::string& resourceId) const
	{
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		return typeResources.find(resourceId) != typeResources.end();
	}

	/*
	* Removes resource from collection (decrements reference counts)
	*/
	template <typename T>
	void Release(const std::string& resourceId)
	{
		// find resource and decrement ref count
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		auto it = typeResources.find(resourceId);

		if (it != typeResources.end())
		{
			it->second.refCount--;
		}

		// if resource has no remaining references remove it
		if (it->second.refCount <= 0)
		{
			it->second.resource->Unload();
			typeResources.erase(it);
		}
	}

	/*
	* Unloads everything in case of emergencies
	*/
	void UnloadAll()
	{
		for (auto& type_map : resources)
		{
			for (auto& resourceData : type_map.second)
			{
				resourceData.second.resource->Unload();
			}
			type_map.second.clear();
		}
		resources.clear();
	}
};