#pragma once

class Instrument;

// Hides the connect card the first time the Web interface has a client after launch, once. A disconnect does
// not bring it back, and a later client does not hide it again. The performer shows or hides it with U or ⌘K.
class ConnectCard {
public:
	// One frame. clients: how many browsers the Web interface has now.
	void frame(Instrument& instrument, int clients);

private:
	bool connected = false;
};
