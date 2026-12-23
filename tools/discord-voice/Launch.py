"""Run the headless LUI bot and optional encrypted playback worker on anonymous pipes."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

Here = Path(__file__).resolve().parent
Keys = ('DISCORD_BOT_TOKEN', 'DISCORD_VOICE_GUILD', 'DISCORD_VOICE_CHANNEL', 'DISCORD_VOICE_OPERATOR',
        'DISCORD_SETUP_GUILD')
Create = getattr(subprocess, 'CREATE_NO_WINDOW', 0)


def CleanEnvironment():
    Keep = {'SYSTEMROOT', 'WINDIR', 'PATH', 'TEMP', 'TMP', 'TMPDIR', 'COMSPEC', 'LANG', 'LC_ALL'}
    return {Key: Value for Key, Value in os.environ.items() if Key.upper() in Keep}


def RunPair(BotArgs, BotEnvironment, VoiceArgs, VoiceEnvironment, Timeout, Capture=False):
    # Supplying both ends directly keeps frames and voice credentials out of
    # the launcher, command arguments and any TCP listener.
    if 'DISCORD_BOT_TOKEN' in VoiceEnvironment:
        raise ValueError('Voice environment must not contain the bot token')
    Output = subprocess.PIPE if Capture else None
    ToAudio, FromBot = os.pipe()
    ToBot, FromAudio = os.pipe()
    Audio, Bot = None, None
    try:
        try:
            Audio = subprocess.Popen(VoiceArgs, env=VoiceEnvironment, stdin=ToAudio, stdout=FromAudio,
                                     stderr=Output, creationflags=Create, close_fds=True)
            Bot = subprocess.Popen(BotArgs, env=BotEnvironment, stdin=ToBot, stdout=FromBot,
                                   stderr=Output, creationflags=Create, close_fds=True)
        finally:
            for Fd in (ToAudio, FromBot, ToBot, FromAudio):
                os.close(Fd)
        _, BotLog = Bot.communicate(timeout=Timeout)
        _, AudioLog = Audio.communicate(timeout=5)
        return Bot.returncode, Audio.returncode, BotLog, AudioLog
    finally:
        for Child in (Bot, Audio):
            if Child is not None and Child.poll() is None:
                Child.kill()
                Child.wait(timeout=5)


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--host', type=Path, required=True)
    Parser.add_argument('--project', type=Path, required=True, help='Path to the staged lui.json')
    Parser.add_argument('--node', default='node')
    Parser.add_argument('--env-key', action='append', default=[], help='Additional configuration key for Luau only')
    Parser.add_argument('--timeout-ms', type=int, default=3600000)
    Args = Parser.parse_args()
    if not os.environ.get('DISCORD_BOT_TOKEN'):
        Parser.error('Set DISCORD_BOT_TOKEN in the launch environment')
    if not 1 <= Args.timeout_ms <= 3600000:
        Parser.error('The stock host accepts 1 through 3600000 ms')
    BotArgs = [str(Args.host.resolve()), '--project', str(Args.project.resolve()), '--stdio', '--context',
               '--grant', 'network.client', '--http-origin', 'https://discord.com', '--http-origin',
               'https://gateway.discord.gg', '--poll-ms', '1', '--timeout-ms', str(Args.timeout_ms)]
    BotEnvironment = CleanEnvironment()
    for Key in dict.fromkeys([*Keys, *Args.env_key]):
        if Key in os.environ:
            BotArgs.extend(['--env-key', Key])
            BotEnvironment[Key] = os.environ[Key]
    BotCode, VoiceCode, _, _ = RunPair(BotArgs, BotEnvironment, [Args.node, str(Here / 'Bridge.cjs')],
                                       CleanEnvironment(), Args.timeout_ms / 1000 + 10)
    if BotCode or VoiceCode:
        print(f'[Discord:Voice] Host exit {BotCode}, adapter exit {VoiceCode}', file=sys.stderr)
    return BotCode or VoiceCode


if __name__ == '__main__':
    raise SystemExit(Main())
