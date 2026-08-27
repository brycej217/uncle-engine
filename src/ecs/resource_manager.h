#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <typeindex>

#include "resource.h"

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

	// two-level map sorting first by type then by id
	std::unordered_map<std::type_index, 
		std::unordered_map<std::string, std::shared_ptr<Resource>>> resources;

public:
	/*
	* Load resource from collection or from disk (signals ownership, returns handle, and increments reference counts)
	*/
	template <typename T, typename... Args>
	std::weak_ptr<T> CreateResource(const std::string& resourceId, Args&&... args)
	{
		// first check cache to see if resource has already been loaded
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		auto it = typeResources.find(resourceId);

		if (it != typeResources.end())
		{
			return std::static_pointer_cast<T>(it->second); // converts shared_ptr<Base> to weak_ptr<Derived>
		}

		// otherwise create resource (from disk, etc.) and construct resource object
		std::shared_ptr<T> resource = std::make_shared<T>(resourceId, std::forward<Args>(args)...);

		// resource successfully loaded, track it in resource manager
		typeResources.emplace(resourceId, resource);
		return resource;
	}

	/*
	* Get resource from resource manager (assumes has already been loaded / pointer calling it is valid) 
	*/
	template <typename T>
	std::weak_ptr<T> GetResource(const std::string& resourceId) const
	{
		// search for resource type map
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		auto it = typeResources.find(resourceId);

		// resource type map found now search for specific resource
		if (it != typeResources.end()) 
		{
			return it->second;
		}
		return {}; // weak_ptr has no nullptr constructor so return {} for an empty weak_ptr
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
	void Destroy(const std::string& resourceId)
	{
		// find resource and decrement ref count
		auto& typeResources = resources[std::type_index(typeid(T))]; // access via typeid (indexable typeid)
		auto it = typeResources.find(resourceId);

		// get resource to clean up and remove it from the map
		typeResources.erase(it);
	}

	/*
	* Unloads everything in case of emergencies
	*/
	void DestroyAll()
	{
		resources.clear();
	}
};