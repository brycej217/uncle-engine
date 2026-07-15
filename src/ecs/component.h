#pragma once

class Entity;

/*
* Represents an isolated piece of functionality that allows entities to
* interact with differnt parts of the engine
*/
class Component
{
protected:
	Entity* owner = nullptr;

public:
	virtual ~Component() = default;

	// virtual interface for child classes to implement
	virtual void Initialize() {} // sets up creation of component and resources
	virtual void Update(float deltaTime) {}	// called once per frame
	virtual void Render() {}

	void SetOwner(Entity* entity) { owner = entity; }
	Entity* GetOwner() const { return owner; }
};