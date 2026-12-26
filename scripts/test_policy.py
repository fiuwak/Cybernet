import unittest
from kill_switch import policy


class GuardTest(unittest.TestCase):
    def test_dual_stack_closed_by_default(self):
        for addr, family in [("192.0.2.1", "ip"), ("2001:db8::1", "ip6")]:
            rules = policy(addr, 443, "tcp")
            self.assertIn("inet cybernet_guard", rules)
            self.assertIn("policy drop", rules)
            self.assertIn(f"{family} daddr {addr} tcp dport 443 accept", rules)
            self.assertNotIn("dport 53 ", rules)
            self.assertNotIn("established", rules)
            self.assertEqual(rules.count(" accept"), 3)

    def test_invalid(self):
        for arg in [
            ("127.0.0.1", 443, "tcp"),
            ("example.org", 80, "tcp"),
            ("192.0.2.1", -1, "udp"),
            ("::1", 443, "tcp"),
            ("fe80::1%lo", 53, "udp"),
        ]:
            with self.assertRaises(ValueError):
                policy(*arg)


if __name__ == "__main__":
    unittest.main()
