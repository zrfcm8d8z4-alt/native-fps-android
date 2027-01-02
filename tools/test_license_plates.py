import re
import unittest

from license_plates import plate_image, plate_number


class PlateChecks(unittest.TestCase):
    def test_police_plate_uses_type_20_pattern_and_colors(self):
        for i in range(22):
            code = plate_number(i, True)
            self.assertRegex(code, r'^[АВЕКМНОРСТУХ] [0-9]{4}$')
            image = plate_image(code, '77', True)
            self.assertEqual(image.getpixel((200, 15)), (22, 72, 152))
            self.assertEqual(image.getpixel((6, 112)), (245, 246, 245))

    def test_civilian_plate_keeps_its_pattern_and_white_field(self):
        code = plate_number(2, False)
        self.assertRegex(code, r'^[АВЕКМНОРСТУХ] [0-9]{3} [АВЕКМНОРСТУХ]{2}$')
        self.assertEqual(plate_image(code, '77').getpixel((200, 15)), (235, 237, 230))


if __name__ == '__main__':
    unittest.main()
