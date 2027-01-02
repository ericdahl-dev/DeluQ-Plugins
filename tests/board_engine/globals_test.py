import unittest

import globals as audit

LINES = """
0000000000000000 g     O .bss\t0000000000000004 a_counter
0000000000000000 u     O .bss._ZN1A5countE\t0000000000000004 A::count
0000000000000000 l     O .data\t0000000000000004 (anonymous namespace)::state
0000000000000000  w    O .data.rel.ro._ZTV1A\t0000000000000018 vtable for A
0000000000000000 g     O .rodata\t0000000000000018 table
0000000000000000 g       .tbss\t0000000000000008 per_thread
0000000000000000 g     F .text\t0000000000000018 work(int, char)
0000000000000000 u     O .bss._ZN10per_plugin5PlaceI1AE6offsetE\t0000000000000008 per_plugin::Place<A>::offset
0000000000000000 l    d  .bss\t0000000000000000 .bss
0000000000000000 g     O .data\t0000000000000008 .hidden hidden_one
""".strip().splitlines()

ON_MAC = """
0000000000000000 (__DATA,__bss) external _a_counter
0000000000000000 (__DATA,__data) weak external A::count
0000000000000000 (__DATA,__data) weak private external [no dead strip] A::other
0000000000000000 (__DATA,__bss) non-external (anonymous namespace)::state
0000000000000004 (common) (alignment 2^2) external _common_one
0000000000000000 (__DATA,__const) weak external vtable for A
0000000000000000 (__TEXT,__const) external _table
0000000000000000 (__DATA,__thread_bss) external _per_thread
0000000000000000 (__DATA,__data) non-external ltmp10
0000000000000000 (__DATA,__bss) weak external per_plugin::Place<A>::offset
                 (undefined) external _somewhere_else
""".strip("\n").splitlines()


class Globals(unittest.TestCase):
    def test_what_can_be_written(self):
        self.assertEqual(audit.changing(LINES), {"a_counter", "A::count", "(anonymous namespace)::state", "hidden_one"})

    def test_what_can_be_written_on_a_mac(self):
        self.assertEqual(audit.changing_on_mac(ON_MAC), {"a_counter", "A::count", "A::other", "(anonymous namespace)::state", "common_one"})

    def test_known(self):
        self.assertEqual(audit.known("# why\na_counter  never written here\nA::f(int, char)::x  the same\n"), {"a_counter", "A::f(int, char)::x"})


if __name__ == "__main__":
    unittest.main()
