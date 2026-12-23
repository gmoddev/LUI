'use strict';
const { Client, Events, Options, version } = require('discord.js');
const Assert = require('node:assert/strict');

const [Origin, CacheProfile] = process.argv.slice(2);
Assert.match(Origin, /^http:\/\/127\.0\.0\.1:\d+$/);
Assert.equal(version, '14.28.1');
const Count = Number(process.env.BENCH_COUNT);
const Warm = Number(process.env.BENCH_WARM);
const Window = Number(process.env.BENCH_WINDOW);
const Ack = Window ? new (require('ws'))(Origin.replace('http:', 'ws:') + '/ack') : null;
const Stamps = new Float64Array(Count);
const Returns = new Float64Array(Count);
const Now = () => Number(process.hrtime.bigint()) / 1e6;
const Settings = {
    intents: 513,
    rest: { api: Origin + '/api' },
    allowedMentions: { parse: [], repliedUser: false },
};
if (CacheProfile === 'NoMessages') {
    Settings.makeCache = Options.cacheWithLimits({ ...Options.DefaultMakeCacheSettings, MessageManager: 0 });
}
const Bot = new Client(Settings);
Assert.equal(Bot.rest.options.api, Origin + '/api');
let Seen = 0;
let Replied = 0;
let Invalid = 0;

function Dump(Name, Times) {
    for (let Index = 0; Index < Times.length; Index += 32) {
        console.log('[Bench:' + Name + '] ' + Array.from(Times.subarray(Index, Index + 32), T => T.toFixed(6)).join(' '));
    }
}

Bot.on(Events.Error, ErrorValue => { throw ErrorValue; });
Bot.on(Events.MessageCreate, Message => {
    const At = Now();
    if (Message.content === 'Finish') {
        const Cached = Message.channel.messages.cache.size;
        Assert.equal(Cached, CacheProfile === 'NoMessages' ? 0 : Math.min(Seen + Replied + 1, 200));
        Assert.equal(Seen, Warm + Count);
        Assert.equal(Invalid, 0);
        if (Ack) Ack.close(1000);
        void Bot.destroy();
        Dump('Received', Stamps);
        if (Replied > 0) Dump('Returned', Returns);
        console.log('[Bench:Done] ' + Seen + ' ' + Replied);
        return;
    }
    Seen++;
    const Index = Seen - Warm - 1;
    if (Message.author.id !== '9007199254740994' || Message.author.bot || Message.id !== String(Seen)) Invalid++;
    if (Index >= 0) Stamps[Index] = At;
    if (Message.content === '!ping') {
        void Message.reply('Pong!').then(Data => {
            const Complete = Now();
            Assert.equal(Data.content, 'Pong!');
            if (Index >= 0) Returns[Index] = Complete;
            Replied++;
        });
    } else if (Message.content !== 'Payload') {
        Invalid++;
    }
    if (Ack && Seen % Window === 0) Ack.send(String(Seen));
});
const Start = () => { void Bot.login('local_test_only'); };
if (Ack) Ack.once('open', Start);
else Start();
