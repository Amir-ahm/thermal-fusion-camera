// The screen: a 4.0 inch panel with the chip ST7796S and 320 x 480 dots, connected over SPI. The class
// below tells the library LovyanGFX about the pins and settings from config.h.
//
// Everything on the screen is drawn through the object "tft" at the end of this file. setup() starts it
// and turns it the right way round; drawing.h sends the picture, sidebar.h the numbers beside it.
#pragma once

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    auto b = _bus.config();
    b.spi_host = SPI2_HOST;
    b.spi_mode = 0;
    b.freq_write = TFT_SPI_HZ;
    // Never used: the wire that would let the screen answer is not connected.
    b.freq_read = 16000000;
    b.spi_3wire = false;
    b.use_lock = true;
    b.dma_channel = SPI_DMA_CH_AUTO;  // strips of the picture are sent in the background
    b.pin_sclk = PIN_TFT_SCK;
    b.pin_mosi = PIN_TFT_MOSI;
    b.pin_miso = -1;
    b.pin_dc = PIN_TFT_DC;
    _bus.config(b);
    _panel.setBus(&_bus);

    auto p = _panel.config();
    p.pin_cs = PIN_TFT_CS;
    p.pin_rst = PIN_TFT_RST;
    p.pin_busy = -1;
    // Counted in upright format. setRotation makes it 480 wide and 320 high.
    p.panel_width = 320;
    p.panel_height = 480;
    p.readable = false;  // the screen cannot be read
    p.invert = TFT_INVERT;
    p.rgb_order = TFT_SWAP_RB;
    p.bus_shared = false;  // nothing else is connected to these wires
    _panel.config(p);
    setPanel(&_panel);
  }
};
static LGFX tft;
