"""check.py itself, on small made trees."""
import tempfile
import unittest
from pathlib import Path

import check


class Check(unittest.TestCase):
    def tree(self, files):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name).resolve()
        for name, text in {"plugins/deluq/DeluqEngine.h": "#include <span>\n", "engine/host_shim/sound.h": "", **files}.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).write_text(text)
        return root

    def test_through_the_interface(self):
        root = self.tree({"plugins/deluq/A.cpp": '#include "DeluqEngine.h"\n// #include "sound.h"\n'})
        self.assertEqual(check.faults(root), [])

    def test_straight_and_by_another_header(self):
        root = self.tree({"plugins/deluq/A.cpp": '#include "sound.h"\n', "plugins/deluq/B.cpp": '#include "common/b.h"\n',
                          "common/b.h": '#include "host_shim/sound.h"\n'})
        self.assertEqual(len(check.faults(root)), 2)

    def test_the_driver_and_its_names(self):
        root = self.tree({"plugins/deluq/A.cpp": '#include "firmware13/F.h"\nhosted::Slot slot;\n', "plugins/deluq/firmware13/F.h": ""})
        self.assertEqual(len(check.faults(root)), 2)

    def test_an_interface_that_isnt_clean(self):
        root = self.tree({"plugins/deluq/DeluqEngine.h": '#include "host_shim/sound.h"\n'})
        self.assertEqual(len(check.faults(root)), 1)

    def test_an_include_that_isnt_found(self):
        self.assertEqual(len(check.faults(self.tree({"plugins/deluq/A.cpp": '#include "nowhere.h"\n'}))), 1)

    def test_the_screens_places(self):
        root = self.tree({"plugins/deluq/deluge_screens/S.cpp": '#include "host_shim/sound.h"\nprocessor_.a();\nprocessor_.a();\n'})
        self.assertEqual(check.places(root), ["S.cpp includes host_shim/sound.h", "S.cpp calls a x2"])
        self.assertEqual(check.faults(root), [])


if __name__ == "__main__":
    unittest.main()
