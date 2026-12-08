#pragma once

#include "control/ControlTable.hpp"
#include "ui/ParamBus.hpp"
#include "util/Json.hpp"

#include <cmath>
#include <string>

// One control's value in the app's JSON files, as "name":value.
inline std::string controlJson(const Control& c, const ParamBus& values) {
	std::string out = jsonString(c.name) + ':';
	switch (c.type) {
	case ControlType::Bool:
		return out + (values.getBool(c.name) ? "true" : "false");
	case ControlType::Int:
		return out + std::to_string(values.getInt(c.name));
	case ControlType::Float:
		return out + jsonFloat(values.getFloat(c.name));
	case ControlType::String:
		return out + jsonString(values.getString(c.name));
	}
	return out + "null";
}

// Reads the value of control c into values. False when the value is not of the control's type.
inline bool readControlJson(JsonReader& in, const Control& c, ParamBus& values) {
	switch (c.type) {
	case ControlType::Bool: {
		bool value;
		if (!in.parseBool(value)) return false;
		values.setBool(c.name, value);
		return true;
	}
	case ControlType::String: {
		std::string value;
		if (!in.parseString(value)) return false;
		values.setString(c.name, value);
		return true;
	}
	case ControlType::Int:
	case ControlType::Float: {
		double value;
		if (!in.parseNumber(value)) return false;
		if (c.type == ControlType::Int)
			values.setInt(c.name, static_cast<int>(std::lround(value)));
		else
			values.setFloat(c.name, static_cast<float>(value));
		return true;
	}
	}
	return false;
}

// Copies control c from one bus to another.
inline void copyControl(const Control& c, const ParamBus& from, ParamBus& to) {
	switch (c.type) {
	case ControlType::Bool:
		to.setBool(c.name, from.getBool(c.name));
		break;
	case ControlType::Int:
		to.setInt(c.name, from.getInt(c.name));
		break;
	case ControlType::Float:
		to.setFloat(c.name, from.getFloat(c.name));
		break;
	case ControlType::String:
		to.setString(c.name, from.getString(c.name));
		break;
	}
}
