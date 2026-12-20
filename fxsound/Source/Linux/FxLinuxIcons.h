/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

#include <JuceHeader.h>

// Status icons for the window and the tray on Linux. On Windows they are the IDI_LOGO_* resources;
// here the same .ico files are embedded (FxLinuxIconData) and their 256x256 PNG entry is decoded.
namespace FxLinuxIcons
{
	enum class Status { White, Red, Blue, Gray };

	// Same choice as FxMainWindow::setIcon() / FxSystemTrayView::setStatus() on Windows.
	Status statusFor(bool power, bool processing);

	juce::Image getImage(Status status);
}
