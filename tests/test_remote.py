import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import remote

class Responses(unittest.TestCase):
    def test_panel_responses_include_commands_with_arguments(self):
        for command in ['panel','panel_sim 7 4095','panel_sim_off','panel_led 2 1']:
            self.assertEqual(remote.expected_response(command),'panel')

    def test_management_commands_wait_for_their_actual_reply(self):
        for command,expected in [('status','status'),('help','help'),('peers','peers'),
                                 ('bindphone','bound'),('bindradio','bound'),('next','sent'),('volup','sent')]:
            self.assertEqual(remote.expected_response(command),expected)

if __name__ == '__main__':
    unittest.main()
