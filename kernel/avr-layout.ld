SECTIONS
{
  .flashfs 0x5000 (NOLOAD) :
  {
    __avr_flashfs_start = .;
    . = . + 0x2C00;
    __avr_flashfs_end = .;
  }

  .bootloader 0x7C00 :
  {
    KEEP(*(.bootloader.reset))
    *(.bootloader)
  }
}
INSERT AFTER .text;

ASSERT(ADDR(.flashfs) + SIZEOF(.flashfs) == 0x7C00,
       "flash filesystem partition has an invalid size");
ASSERT(ADDR(.bootloader) + SIZEOF(.bootloader) <= 0x8000,
       "boot flash service exceeds the Uno boot section");
