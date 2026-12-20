/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

// Linux part of FxSystemTrayView: the icon itself, its status and notifications.
// The menu (showContextMenu, addOutputDeviceMenu) is shared with Windows in GUI/FxSystemTrayView.cpp.

#include <JuceHeader.h>

#if !JUCE_WINDOWS

#include "../GUI/FxSystemTrayView.h"
#include "FxLinuxIcons.h"

FxSystemTrayView::FxSystemTrayView()
{
    FxModel::getModel().addListener(this);

    custom_notification_ = true;

    addIcon();
}

FxSystemTrayView::~FxSystemTrayView()
{
    FxModel::getModel().removeListener(this);
}

void FxSystemTrayView::addIcon()
{
    auto power = FxModel::getModel().getPowerState();
    auto processing = power && FxController::getInstance().isAudioProcessing();
    auto image = FxLinuxIcons::getImage(FxLinuxIcons::statusFor(power, processing));

    // The second image is the template used by macOS; Linux uses the first one.
    setIconImage(image, image);
    setIconTooltip("FxSound");
}

void FxSystemTrayView::setStatus(bool power, bool processing)
{
    auto image = FxLinuxIcons::getImage(FxLinuxIcons::statusFor(power, processing));
    setIconImage(image, image);

    String param = power ? TRANS("on") : TRANS("off");
    String tool_tip = String(TRANS("FxSound is %s.")).replaceFirstOccurrenceOf("%s", param);
    tool_tip << "\n\n" << TRANS("Output: ") << String(FxModel::getModel().getSelectedOutput().deviceFriendlyName.c_str());
    setIconTooltip(tool_tip);
}

void FxSystemTrayView::mouseDown(const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }

    auto& controller = FxController::getInstance();
    if (controller.isMainWindowVisible())
        controller.hideMainWindow();
    else
        controller.showMainWindow();
}

// Where popups (notifications, the lite window) go: the corner of the screen closest to the tray
// icon when its position is known, otherwise the top-right corner (where most Linux panels keep it).
Point<int> FxSystemTrayView::getSystemTrayWindowPosition(int width, int height)
{
    Point<int> pos = { 0, 0 };

    auto* display = Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (display == nullptr)
        return pos;

    auto area = display->userArea;
    auto icon = isOnDesktop() ? getScreenBounds() : juce::Rectangle<int>();
    bool left = !icon.isEmpty() && icon.getCentreX() < area.getCentreX();
    bool top = icon.isEmpty() || icon.getCentreY() < area.getCentreY();

    pos.x = left ? area.getX() + 10 : area.getRight() - width - 10;
    pos.y = top ? area.getY() + 10 : area.getBottom() - height - 10;
    return pos;
}

void FxSystemTrayView::showNotification()
{
    String message;
    std::pair<String, String> link;
    FxModel::getModel().popMessage(message, link);

    if (message.isEmpty())
        return;

    notification_.setMessage(message, link);
    Point<int> pos = getSystemTrayWindowPosition(notification_.getWidth(), notification_.getHeight());
    notification_.setBounds(pos.x, pos.y, notification_.getWidth(), notification_.getHeight());
    notification_.showMessage();
}

#endif
