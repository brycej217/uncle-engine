#pragma once

#include <string>
#include <vector>
#include <memory>

#include "component.h"

/*
* Represents an object which contains various pieces of functionality
* through its components.
*/
class Entity
{
public:
	Entity(const std::string& entityName) : name{ entityName } {}

	// getters and setters
	const std::string& GetName() const { return name; }
	bool IsActive() const { return active; }
	void SetActive(bool isActive) { active = isActive; }

private:
	std::string name;
	bool active = true;
	std::vector<std::unique_ptr<Component>> components;

public:
	// entity component calling functions
	void Initialize()
	{
		for (auto& component : components)
		{
			component->Initialize();
		}
	}

	void Update(float deltaTime)
	{
		for (auto& component : components)
		{
			component->Update(deltaTime);
		}
	}

	void Render()
	{
		for (auto& component : components)
		{
			component->Render();
		}
	}

	/*
	* create and add component of certain type to entity
	*/
	template <typename T, typename... Args> // declare template parameter pack to represent collection of types
	T* AddComponent(Args&&... args) // declare function parameter pack with && to represent collection of variables with value category preserved
	{
		// check if T is a component
		static_assert(std::is_base_of<Component, T>::value, "T must derive from class Component");

		// create component by forwarding arguments to T constructor + make unique pointer
		auto component = std::make_unique<T>(std::forward<Args>(args)...);

		// set owner of component to this entity
		T* componentPtr = component.get();
		componentPtr->SetOnwer(this);

		// move ownership of component to components vector
		components.push_back(std::move(component));

		return componentPtr;
	}

	/*
	* searches component vector for specific component type
	* TODO: optimize this
	*/
	template <typename T>
	T* GetComponent()
	{
		for (auto& component : components)
		{
			if (T* result = dynamic_cast<T*>(component.get())) // std::dynamic_cast will return nullptr if cast fails
			{
				return result;
			}
		}

		return nullptr; // component was not found
	}

	/*
	* Removes component from entity
	*/
	template <typename T>
	bool RemoveComponent()
	{
		for (auto it = components.begin(); it != components.end(); ++it)
		{
			if (dynamic_cast<T*>(it->get()))
			{
				components.erase(it); // component was found erase it from component list
				return true;
			}
		}

		return false; // component was not removed
	}
};