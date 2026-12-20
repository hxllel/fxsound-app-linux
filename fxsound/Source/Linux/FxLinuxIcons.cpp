/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "FxLinuxIcons.h"
#include "FxLinuxIconData.h"
#include "../GUI/FxTheme.h"

namespace
{
	uint32_t readLE32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
	uint16_t readLE16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

	// Returns the largest PNG-compressed entry of an .ico file (all FxSound icons have a 256x256 one).
	juce::Image decodeIco(const void* data, int size)
	{
		auto* bytes = static_cast<const uint8_t*>(data);
		if (size < 6 || readLE16(bytes + 2) != 1)
			return {};

		int count = readLE16(bytes + 4);
		juce::Image best;
		for (int i = 0; i < count && 6 + 16 * (i + 1) <= size; i++)
		{
			auto* entry = bytes + 6 + 16 * i;
			uint32_t length = readLE32(entry + 8);
			uint32_t offset = readLE32(entry + 12);
			if (offset + (uint64_t)length > (uint64_t)size || length < 8)
				continue;
			if (std::memcmp(bytes + offset, "\x89PNG", 4) != 0)
				continue;

			auto image = juce::ImageFileFormat::loadFrom(bytes + offset, length);
			if (image.isValid() && image.getWidth() > best.getWidth())
				best = image;
		}
		return best;
	}
}

FxLinuxIcons::Status FxLinuxIcons::statusFor(bool power, bool processing)
{
	if (!power)
		return Status::Gray;
	if (!processing)
		return Status::White;
	return FxTheme::getThemeMode() == FxThemeMode::Dark ? Status::Red : Status::Blue;
}

juce::Image FxLinuxIcons::getImage(Status status)
{
	// Decoded once; juce::Image is reference counted, so copies are cheap.
	static const juce::Image white = decodeIco(FxLinuxIconData::white_logo_ico, FxLinuxIconData::white_logo_icoSize);
	static const juce::Image red   = decodeIco(FxLinuxIconData::red_logo_ico,   FxLinuxIconData::red_logo_icoSize);
	static const juce::Image blue  = decodeIco(FxLinuxIconData::blue_logo_ico,  FxLinuxIconData::blue_logo_icoSize);
	static const juce::Image gray  = decodeIco(FxLinuxIconData::gray_logo_ico,  FxLinuxIconData::gray_logo_icoSize);

	switch (status)
	{
	case Status::Red:  return red;
	case Status::Blue: return blue;
	case Status::Gray: return gray;
	case Status::White:
	default:           return white;
	}
}
