#pragma once

namespace XboxUsb {
void configure(bool enabled, bool claimRecognized);
void devicesChanged();
void refresh();
}
