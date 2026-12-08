#pragma once

#include <string>

// Draws the connect card in the middle of the main window: the QR code and the URL of the Web interface, or
// that it could not start. Call between ImGui::NewFrame and ImGui::Render.
void drawConnectCard(const std::string& url, bool listening);
