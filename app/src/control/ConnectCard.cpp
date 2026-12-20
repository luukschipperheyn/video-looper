#include "control/ConnectCard.hpp"

#include "control/Instrument.hpp"

void ConnectCard::frame(Instrument& instrument, int clients) {
	if (connected || clients <= 0) return;
	connected = true;
	instrument.setSwitch("show_card", false);
}
