#include "image_resource.h"

#include <iostream>
#include <stb_image.h>

ImageResource::ImageResource(const std::string& id, const ImageDesc& desc, const void* data, const Device* device)
	: ImageResource(id, device)
{
	m_image = m_device->createImage(desc, data);
}

// retrieve and create texture from disc using resource id
bool ImageResource::doLoad()
{
	int width, height, channels;
	stbi_uc* pixels = stbi_load(GetId().c_str(), &width, &height, &channels, STBI_rgb_alpha);
	if (!pixels) 
	{
		std::cerr << "Failed to load texture: " << GetId().c_str() << " (" << stbi_failure_reason() << ")\n";
		return false; // load failed (get resource manager to return empty handle
	}

	VkDeviceSize imageSize = static_cast<VkDeviceSize>(width) * height * 4;

	ImageDesc imageDesc
	{
		.size = imageSize,
		.usage = VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = VK_FORMAT_R8G8B8A8_SRGB, // TODO: query channels
		.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
		.width = static_cast<uint32_t>(width),
		.height = static_cast<uint32_t>(height)
	};

	m_device->createImage(imageDesc, pixels);
	stbi_image_free(pixels);
	return true;
}

bool ImageResource::doUnload()
{
	return false;
}
