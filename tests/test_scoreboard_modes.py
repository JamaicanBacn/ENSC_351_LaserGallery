import importlib.util
import json
from pathlib import Path
import socket
import threading
import tempfile
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
from urllib.request import Request, urlopen

spec = importlib.util.spec_from_file_location('scoreboard', Path(__file__).resolve().parents[1] / 'scoreboard' / 'server.py')
scoreboard = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scoreboard)

class FakeProcess:
    pid = 123
    def poll(self): return None

class ScoreboardModesTest(unittest.TestCase):
    def setUp(self):
        self.control = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.game = scoreboard.Game(self.control)
        self.server = scoreboard.ThreadingHTTPServer(('127.0.0.1', 0), scoreboard.handler_for(self.game, 'http://localhost'))
        self.thread = threading.Thread(target=self.server.serve_forever)
        self.thread.start()
        self.url = 'http://127.0.0.1:%d/api/start' % self.server.server_port

    def tearDown(self):
        self.server.shutdown()
        self.thread.join()
        self.server.server_close()
        self.control.close()

    def post(self, body):
        return urlopen(Request(self.url, data=json.dumps(body).encode(), headers={'Content-Type': 'application/json'}))

    def test_modes_start_correct_executable(self):
        for mode in range(1, 5):
            self.game.process = None
            with patch.object(scoreboard.subprocess, 'Popen', return_value=FakeProcess()) as launch:
                result = json.load(self.post({'mode': mode}))
            self.assertEqual(result['mode'], mode)
            self.assertEqual(launch.call_args.args[0][-2:], ['--play', str(mode)])

    def test_invalid_mode_never_launches(self):
        for mode in (0, 5, 6, 7, -1, '3', True):
            with patch.object(scoreboard.subprocess, 'Popen') as launch:
                with self.assertRaises(HTTPError) as error:
                    self.post({'mode': mode})
                self.assertEqual(error.exception.code, 400)
                launch.assert_not_called()

    def test_sound_volumes_are_saved_and_validated(self):
        with tempfile.TemporaryDirectory() as temp, patch.object(scoreboard, 'SOUND_SETTINGS', Path(temp) / 'sound-volumes.txt'):
            url = self.url.replace('/api/start', '/api/sound-volumes')
            self.assertEqual(json.load(urlopen(url)), [100] * 6)
            values = [20, 30, 40, 50, 60, 70]
            request = Request(url, data=json.dumps(values).encode(), headers={'Content-Type': 'application/json'})
            self.assertEqual(json.load(urlopen(request)), values)
            self.assertEqual(json.load(urlopen(url)), values)
            request = Request(url, data=json.dumps([101] * 6).encode(), headers={'Content-Type': 'application/json'})
            with self.assertRaises(HTTPError): urlopen(request)
            self.assertEqual(json.load(urlopen(url)), values)

    def test_finishing_state_shows_results_while_round_is_busy(self):
        self.game.process = FakeProcess()
        self.control.bind(('127.0.0.1', 0))
        self.control.setblocking(False)
        sender = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        update = dict(pid=123, stage='finishing', target=1, player1='25', player2='10', deadline_ns=0,
                      round_deadline_ns=0, window_ms=0, volume=20, hit_targets=0, hit_counts=[1]*6, streak=0)
        sender.sendto(json.dumps(update).encode(), self.control.getsockname())
        self.game._receive_updates()
        state = self.game.snapshot()
        self.assertEqual(state['phase'], 'finished')
        self.assertTrue(state['round_busy'])
        self.assertEqual(state['target_hits'], [1]*6)
        sender.close()

    def test_result_actions_request_skip_and_queue_transition(self):
        for action in ("start", "reset"):
            with self.subTest(action=action):
                receiver = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                receiver.bind(('127.0.0.1', 0))
                receiver.settimeout(1)
                self.game.process = FakeProcess()
                self.game.state["phase"] = "finished"
                self.game.peer = receiver.getsockname()
                self.game.next_action = None
                state = self.game.action(action, 3)
                self.assertTrue(state["transition_pending"])
                self.assertEqual(self.game.next_action, (action, 3))
                self.assertEqual(receiver.recv(16), b"skip")
                receiver.close()

    def test_round_deadline_validation(self):
        update = dict(stage='active', target=1, player1='0', player2='0', deadline_ns=1,
                      round_deadline_ns=2, window_ms=1000, volume=20, hit_targets=0, hit_counts=[0]*6, streak=0)
        self.assertTrue(scoreboard.valid_update(update))
        update['streak'] = 20
        self.assertTrue(scoreboard.valid_update(update))
        update['streak'] = 100001
        self.assertFalse(scoreboard.valid_update(update))
        update['streak'] = 0
        update['round_deadline_ns'] = -1
        self.assertFalse(scoreboard.valid_update(update))

if __name__ == '__main__':
    unittest.main()
