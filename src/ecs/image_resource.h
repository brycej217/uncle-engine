#pragma once

#include <string>

#include "resource.h"
#include "image.h"
#include "device.h"

class ImageResource : public Resource
{
public:
	explicit ImageResource(const std::string& id, const Device* device) 
		: Resource(id) 
		, m_device{device}
	{};
	~ImageResource() override { Unload(); }

	// upload constructor
	ImageResource(const std::string& id, const ImageDesc& desc, const void* data, const Device* device);

	// accessor methods
	const VkImageView GetView() const { return m_image.view(); }
	const VkImageLayout GetLayout() const { return m_image.layout(); }

protected:
	bool doLoad() override;
	bool doUnload() override;

private:
	const Device* m_device = nullptr; // borrowed handle
	Image m_image;
};