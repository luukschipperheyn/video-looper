#include "ui/ConnectCardView.hpp"

#include "imgui.h"
#include "remote/QrCode.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

namespace {

constexpr float kQuiet = 4.0f; // light modules around the code, as the QR spec asks
constexpr float kPad = 28.0f;
constexpr float kGap = 14.0f;

const std::vector<std::vector<bool>>& qrFor(const std::string& url) {
	static std::string encoded;
	static std::vector<std::vector<bool>> grid;
	if (url != encoded) {
		encoded = url;
		grid = qrEncode(url);
	}
	return grid;
}

struct Line {
	const char* text;
	float size;
	ImU32 color;
};

} // namespace

void drawConnectCard(const std::string& url, bool listening) {
	ImGuiViewport* vp = ImGui::GetMainViewport();
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	ImFont* font = ImGui::GetFont();
	const float base = ImGui::GetFontSize();

	const std::vector<std::vector<bool>>& qr = listening ? qrFor(url) : qrFor(std::string());
	const float modules = qr.empty() ? 0.0f : float(qr.size()) + 2.0f * kQuiet;
	const float cell = modules > 0 ? std::clamp(std::floor(vp->Size.y * 0.45f / modules), 3.0f, 10.0f) : 0.0f;
	const float qrSide = cell * modules;

	std::vector<Line> lines;
	if (listening) {
		lines.push_back({"Scan with the iPad to play", base * 1.6f, IM_COL32(240, 240, 240, 255)});
		lines.push_back({url.c_str(), base * 1.2f, IM_COL32(170, 170, 180, 255)});
	} else {
		lines.push_back({"Web interface could not start", base * 1.6f, IM_COL32(245, 110, 110, 255)});
	}

	float width = qrSide;
	float height = qrSide;
	for (const Line& line : lines) {
		ImVec2 size = font->CalcTextSizeA(line.size, FLT_MAX, 0.0f, line.text);
		width = std::max(width, size.x);
		height += (height > 0 ? kGap : 0.0f) + size.y;
	}
	width += kPad * 2;
	height += kPad * 2;

	const ImVec2 centre(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f);
	const ImVec2 topLeft(std::floor(centre.x - width * 0.5f), std::floor(centre.y - height * 0.5f));
	draw->AddRectFilled(topLeft, ImVec2(topLeft.x + width, topLeft.y + height), IM_COL32(20, 20, 24, 235), 14.0f);

	float y = topLeft.y + kPad;
	if (qrSide > 0) {
		const ImVec2 origin(std::floor(centre.x - qrSide * 0.5f), y);
		draw->AddRectFilled(origin, ImVec2(origin.x + qrSide, origin.y + qrSide), IM_COL32_WHITE);
		for (size_t row = 0; row < qr.size(); ++row)
			for (size_t col = 0; col < qr.size(); ++col) {
				if (!qr[row][col]) continue;
				ImVec2 a(origin.x + (float(col) + kQuiet) * cell, origin.y + (float(row) + kQuiet) * cell);
				draw->AddRectFilled(a, ImVec2(a.x + cell, a.y + cell), IM_COL32_BLACK);
			}
		y += qrSide + kGap;
	}
	for (const Line& line : lines) {
		ImVec2 size = font->CalcTextSizeA(line.size, FLT_MAX, 0.0f, line.text);
		draw->AddText(font, line.size, ImVec2(std::floor(centre.x - size.x * 0.5f), y), line.color, line.text);
		y += size.y + kGap;
	}
}
