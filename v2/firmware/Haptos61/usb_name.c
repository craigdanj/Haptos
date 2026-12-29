// The name your computer shows for the keyboard.
#include "usb_names.h"

#define PRODUCT_NAME {'H', 'a', 'p', 't', 'o', 's', ' ', '6', '1'}
#define PRODUCT_NAME_LEN 9

struct usb_string_descriptor_struct usb_string_product_name = {2 + PRODUCT_NAME_LEN * 2, 3, PRODUCT_NAME};
