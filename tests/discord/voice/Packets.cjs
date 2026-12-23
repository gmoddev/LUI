'use strict';
// Interoperability checks with an ephemeral session key supplied by our local
// voice peer. Only the outer RTP transport is opened. DAVE audio stays opaque.
const Assert = require('node:assert/strict');
const { createDecipheriv } = require('node:crypto');
const Fs = require('node:fs');
if (process.argv[2] === 'endpoints') {
    const { ValidEndpoint } = require('../../../tools/discord-voice/Bridge.cjs');
    for (const Host of ['rotterdam123.discord.media:443', 'us-west14.discord.gg', 'example.voice.discord.media']) {
        Assert.equal(ValidEndpoint(Host), true);
    }
    for (const Host of [null, 12, '', '127.0.0.1:443', 'voice.discord.gg@localhost', 'fake.discord.media.example.org',
        'us-east.discord.media:8443', 'wss://us-east.discord.gg', 'us-east.discord.gg/path', 'us-east.discord.gg?token=x']) {
        Assert.equal(ValidEndpoint(Host), false);
    }
} else if (process.argv[2] === 'sample') {
    const Opus = require('opusscript');
    const Encoder = new Opus(48000, 2, Opus.Application.AUDIO);
    const Pcm = Buffer.alloc(3840);
    for (let Sample = 0; Sample < 960; Sample++) {
        const Value = Math.floor(3000 * Math.sin(2 * Math.PI * Sample / 60));
        Pcm.writeInt16LE(Value, Sample * 4);
        Pcm.writeInt16LE(Value, Sample * 4 + 2);
    }
    process.stdout.write(Encoder.encode(Pcm, 960).toString('hex'));
    Encoder.delete();
} else {
    const { Key, Frames, Source } = JSON.parse(Fs.readFileSync(0, 'utf8'));
    let Data = 0;
    for (const [Index, Text] of Frames.entries()) {
        const Frame = Buffer.from(Text, 'hex');
        const Nonce = Buffer.alloc(12);
        Frame.copy(Nonce, 0, Frame.length - 4);
        const Open = createDecipheriv('aes-256-gcm', Buffer.from(Key, 'hex'), Nonce);
        Open.setAAD(Frame.subarray(0, 12));
        Open.setAuthTag(Frame.subarray(-20, -4));
        const Body = Buffer.concat([Open.update(Frame.subarray(12, -20)), Open.final()]);
        if ((Index >= 16 && Index < 21) || Index >= 24) {
            Assert.equal(Body.toString('hex'), 'f8fffe');
        } else {
            Assert.equal(Body.readUInt16BE(Body.length - 2), 0xfafa);
            Assert.notEqual(Body.toString('hex'), Source);
            Data++;
        }
    }
    Assert.equal(Data, 19);
    console.log('[Discord:Voice] Authenticated 29 RTP packets, 19 DAVE frames, 10 silence frames');
}
