#pragma once

#include "resources.h"

#include <unordered_map>
#include <tuple>

// a table of gpu data whose resources are allocated and accessed via handles
template <typename T>
class Table
{
public:
	Handle<T> Add(const T& data)
	{
		Handle<T> res{static_cast<uint32_t>(items.size())};
		items.push_back(data);
		return res;
	}

	Handle<T> Add(T&& data)
	{
		Handle<T> res{ static_cast<uint32_t>(items.size())};
		items.push_back(std::move(data));
		return res;
	}

	T* Get(Handle<T> handle)
	{
		return &items[handle.index];
	}

	const T* Get(Handle<T> handle) const
	{
		return &items[handle.index];
	}

	const std::vector<T>& Items() const { return items; }

private:
	std::vector<T> items;
};

// pool manager that contains all tables and manages allocation and resource access
class Pool
{
public:
	template <typename T>
	Table<T>& GetTable() { return std::get<Table<T>>(tables); }

	template <typename T>
	const Table<T>& GetTable() const {return std::get<Table<T>>(tables); }

	template <typename T>
	Handle<T> Add(const T& data) { return GetTable<T>().Add(data); }

	template <typename T>
	Handle<T> Add(T&& data) { return GetTable<T>().Add(std::move(data)); }

	template <typename T>
	T* Get(Handle<T> handle) { return GetTable<T>().Get(handle); }

	template <typename T>
	const T* Get(Handle<T> handle) const { return GetTable<T>().Get(handle); }

private:
	std::tuple<Table<GPUMesh>, Table<GPUMaterial>, Table<GPUTexture>, Table<GPUMeshBacking>> tables;
};