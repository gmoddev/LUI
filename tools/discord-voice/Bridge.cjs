'use strict';
// This process receives voice-session details and a bounded stream of audio.
// The launcher keeps the bot token and other application secrets out of its environment.
const { joinVoiceChannel, VoiceConnectionStatus, version } = require('@discordjs/voice');
const OpusScript = require('opusscript');
const { performance: Clock } = require('node:perf_hooks');
const { Buffer } = require('node:buffer');
const Silence = Buffer.from([0xf8, 0xff, 0xfe]);
const Streams = new Map();
const IsId = Value => typeof Value === 'string' && /^\d{1,20}$/.test(Value);
const Credit = 12;

function ValidEndpoint(Value) {
    return typeof Value === 'string' && /^[a-z0-9-]+(?:\.voice)?\.discord\.(?:media|gg)(?::443)?$/i.test(Value);
}

function Output(Session, Op, Fields = {}) {
    if (process.stdout.writableLength > 65536) throw Error('PipeFull');
    process.stdout.write(JSON.stringify({ Op, GuildId: Session.GuildId, Id: Session.Id, ...Fields }) + '\n');
}

class Stream {
    constructor(Header) {
        this.GuildId = Header.GuildId;
        this.Id = Header.Id;
        this.ChannelId = Header.ChannelId;
        this.Track = null;
        this.Closing = false;
        this.Status = 'Connecting';
        this.State = null;
        this.PendingServer = null;
        this.Started = Clock.now();
        this.Next = null;
        this.Silence = 0;
        this.Connection = joinVoiceChannel({
            guildId: this.GuildId,
            channelId: this.ChannelId,
            selfDeaf: true,
            selfMute: false,
            daveEncryption: true,
            adapterCreator: Methods => {
                this.Adapter = Methods;
                return {
                    sendPayload: Packet => {
                        if (this.Closing || Packet.op !== 4 || Packet.d.guild_id !== this.GuildId ||
                            Packet.d.channel_id !== this.ChannelId) return false;
                        this.State = null;
                        this.PendingServer = null;
                        Output(this, 'State', { ChannelId: this.ChannelId });
                        return true;
                    },
                    destroy: () => {},
                };
            },
        });
        this.Connection.on('error', () => this.Fail('VoiceTransportFailed'));
        this.Connection.on('stateChange', () => this.Check());
        this.Connection.on('transitioned', () => this.Check());
        this.Watch = setInterval(() => this.Check(), 250);
    }

    // Only issue an audio packet after the pinned DAVE implementation has
    // installed the group keys. A voice-WebSocket READY alone is insufficient.
    Encrypted() {
        const State = this.Connection.state;
        if (State.status !== VoiceConnectionStatus.Ready) return false;
        const Dave = State.networking.state.dave;
        return Dave?.protocolVersion > 0 && Dave.session?.ready === true;
    }

    Check() {
        if (this.Closing) return;
        const State = this.Connection.state;
        if (State.status === VoiceConnectionStatus.Destroyed) return this.Fail('VoiceTransportFailed');
        let Status = 'Connecting';
        if (State.status === VoiceConnectionStatus.Ready) {
            if (!(State.networking.state.dave?.protocolVersion > 0)) return this.Fail('EncryptionRequired');
            Status = this.Encrypted() ? 'Ready' : 'WaitingForPeers';
            this.Started = Clock.now();
        } else if (Clock.now() - this.Started > 20000) {
            return this.Fail('VoiceTimeout');
        }
        if (Status !== this.Status) {
            this.Status = Status;
            Output(this, Status);
        }
        if (Status === 'Ready') this.Schedule();
    }

    Server() {
        if (!this.State || !this.PendingServer) return;
        const Packet = this.PendingServer;
        this.PendingServer = null;
        this.Adapter.onVoiceServerUpdate(Packet);
    }

    Handle(Header, Bytes) {
        switch (Header.Op) {
            case 'VoiceState': {
                if (Header.ChannelId !== this.ChannelId || !IsId(Header.UserId) ||
                    typeof Header.SessionId !== 'string' || !Header.SessionId || Header.SessionId.length > 256) {
                    return this.Fail('InvalidState');
                }
                this.State = { guild_id: this.GuildId, channel_id: this.ChannelId, user_id: Header.UserId,
                    session_id: Header.SessionId, self_deaf: true, self_mute: false };
                this.Adapter.onVoiceStateUpdate(this.State);
                this.Server();
                return;
            }
            case 'VoiceServer': {
                if (Header.Endpoint !== null && !ValidEndpoint(Header.Endpoint)) return this.Fail('InvalidEndpoint');
                if (typeof Header.Token !== 'string' || !Header.Token || Header.Token.length > 2048) {
                    return this.Fail('InvalidState');
                }
                this.PendingServer = { guild_id: this.GuildId, token: Header.Token, endpoint: Header.Endpoint };
                this.Server();
                return;
            }
            case 'Rejoin':
                this.Connection.rejoin();
                return;
            case 'Leave':
                this.Close();
                return;
            case 'Play':
                if (Header.Format !== 'PCM' && Header.Format !== 'Opus') return this.Fail('InvalidAudio');
                this.Discard();
                clearTimeout(this.Timer);
                this.Timer = null;
                this.Silence = 0;
                this.Track = {
                    Id: Header.Track, Format: Header.Format, End: false, Paused: false, Frames: 0,
                    Queue: [], Requested: 0, Underruns: 0, Started: false,
                    Encoder: Header.Format === 'PCM' ? new OpusScript(48000, 2, OpusScript.Application.AUDIO) : null,
                };
                this.Request();
                return;
            default:
                break;
        }
        const Track = this.Track;
        if (!Track || Header.Track !== Track.Id) return; // Already stopped or replaced.
        switch (Header.Op) {
            case 'Frame':
                if (Track.Requested <= 0 || Track.End || !Bytes.length ||
                    (Track.Encoder ? Bytes.length !== 3840 : Bytes.length > 1275)) return this.Fail('InvalidAudio');
                Track.Requested--;
                Track.Queue.push(Track.Encoder ? Track.Encoder.encode(Bytes, 960) : Buffer.from(Bytes));
                break;
            case 'Finish':
                Track.End = true;
                break;
            case 'Stop':
                this.Tail();
                this.Discard();
                break;
            case 'Pause':
                Track.Paused = true;
                this.Tail();
                break;
            case 'Resume':
                Track.Paused = false;
                this.Silence = 0;
                break;
            default:
                throw Error('InvalidCommand');
        }
        this.Schedule();
    }

    Request() {
        const Track = this.Track;
        if (!Track || Track.End || Track.Requested || Track.Queue.length > 5) return;
        Track.Requested = Credit - Track.Queue.length;
        Output(this, 'Need', { Track: Track.Id, Count: Track.Requested });
    }
    Schedule() {
        if (this.Closing || this.Timer || !this.Encrypted()) return;
        const Track = this.Track;
        if (!this.Silence && (!Track || Track.Paused || (!Track.Started && !Track.End && Track.Queue.length < 4))) return;
        const Now = Clock.now();
        // Absorb short jitter, never burst a backlog to catch up after a stall.
        if (this.Next === null || this.Next < Now - 10) this.Next = Now;
        this.Timer = setTimeout(() => {
            this.Timer = null;
            if (!this.Encrypted() || this.Closing) return;
            try { this.Tick(); } catch { this.Fail('VoiceTransportFailed'); }
        }, Math.max(0, Math.round(this.Next - Now)));
    }
    Tail() {
        if (this.Track?.Started && !this.Silence) this.Silence = 5;
    }
    Tick() {
        const Track = this.Track;
        let Frame = null;
        if (!this.Silence && Track && !Track.Paused) {
            if (Track.Queue.length) {
                Track.Started = true;
                Track.Frames++;
                Frame = Track.Queue.shift();
                this.Request();
            } else if (Track.End) {
                this.Tail();
                if (!this.Silence) return this.Complete();
            } else {
                Track.Underruns++;
                Frame = Silence;
                this.Request();
            }
        }
        if (this.Silence) {
            Frame = Silence;
            this.Silence--;
        }
        if (!Frame) return;
        if (!this.Connection.playOpusPacket(Frame)) return this.Fail('VoiceTransportFailed');
        this.Next += 20;
        if (!this.Silence && Frame === Silence && (!Track || Track.End || Track.Paused)) {
            this.Connection.setSpeaking(false);
            this.Next = null;
            if (Track && Track.End && !Track.Paused) this.Complete();
            return;
        }
        this.Schedule();
    }
    Complete() {
        const { Id: Track, Frames, Underruns } = this.Track;
        this.Discard();
        Output(this, 'Ended', { Track, Frames, Underruns });
    }
    Discard() {
        this.Track?.Encoder?.delete();
        this.Track = null;
    }
    Fail(Reason) {
        if (this.Closing) return;
        Output(this, 'Error', { Reason });
        this.Close();
    }
    Close() {
        if (this.Closing) return;
        this.Closing = true;
        clearInterval(this.Watch);
        clearTimeout(this.Timer);
        this.Discard();
        Streams.delete(this.GuildId);
        if (this.Connection.state.status !== VoiceConnectionStatus.Destroyed) this.Connection.destroy(false);
    }
}

function Route(Header, Bytes) {
    if (Header.Op === 'Shutdown') {
        for (const Session of Streams.values()) Session.Close();
        return;
    }
    if (!IsId(Header.GuildId) || !Number.isSafeInteger(Header.Id)) throw Error('InvalidSession');
    let Session = Streams.get(Header.GuildId);
    if (Header.Op === 'Join') {
        if (!IsId(Header.ChannelId) || Session || Streams.size >= 32) throw Error('InvalidJoin');
        Session = new Stream(Header);
        Streams.set(Header.GuildId, Session);
    } else if (Session && Session.Id === Header.Id) {
        try { Session.Handle(Header, Bytes); } catch { Session.Fail('VoiceTransportFailed'); }
    }
}

function Start() {
    if (version !== '0.19.2' || process.env.DISCORD_BOT_TOKEN) throw Error('InvalidEnvironment');
    let Pending = Buffer.alloc(0);
    let Header;
    process.stdin.on('data', Chunk => {
        Pending = Pending.length ? Buffer.concat([Pending, Chunk]) : Chunk;
        while (Pending.length) {
            if (!Header) {
                const End = Pending.indexOf(10);
                if (End > 8192 || (End === -1 && Pending.length > 8192)) throw Error('HeaderLimit');
                if (End === -1) return;
                Header = JSON.parse(Pending.subarray(0, End).toString('utf8'));
                Pending = Pending.subarray(End + 1);
            }
            const Size = Header.Size ?? 0;
            if (!Number.isInteger(Size) || Size < 0 || Size > 3840 ||
                ((Header.Op === 'Frame') !== (Size > 0))) throw Error('InvalidFrame');
            if (Pending.length < Size) return;
            Route(Header, Pending.subarray(0, Size));
            Pending = Pending.subarray(Size);
            Header = undefined;
        }
    });
    process.stdin.on('end', () => {
        for (const Session of Streams.values()) Session.Close();
        process.exitCode = Header || Pending.length ? 1 : 0;
    });
}

if (require.main === module) {
    const Abort = () => {
        // Neither arbitrary network errors nor packet fields are safe to print.
        process.stderr.write('[Discord:Voice] Adapter stopped\n');
        process.exit(1);
    };
    process.on('uncaughtException', Abort);
    process.on('unhandledRejection', Abort);
    Start();
}

module.exports = { ValidEndpoint };
