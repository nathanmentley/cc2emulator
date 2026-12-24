CC2C = ../../utils/sdk/bin/cc2c
CC2FS = ../../utils/cc2fs/cc2fs

IMAGE = example.ccvf
TARGET = MAIN.PRG
SOURCE = main.c

.PHONY: all clean

all: $(IMAGE)

$(TARGET): $(SOURCE)
	$(CC2C) $(SOURCE) -o $(TARGET)

$(IMAGE): $(TARGET)
	$(CC2FS) new $(IMAGE)
	$(CC2FS) put $(IMAGE) $(TARGET)

clean:
	rm -f $(IMAGE)
	rm -f $(TARGET)
	rm -rf *.build