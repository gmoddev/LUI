'use strict';
const Assert = require('node:assert/strict');
const WS = require('ws');
const {inflateSync} = require('node:zlib');
const {Client, Events, Options, Partials, version} = require('discord.js');
const Env = process.env;
const Origin = process.argv[2];
Assert.match(Origin,/^https?:\/\/127\.0\.0\.1:\d+$/);
Assert.equal(version,'14.28.1');
const Warm = Number(Env.BENCH_WARM), Count = Number(Env.BENCH_COUNT);
const Capacity = Number(Env.FAIR_CACHE);
if (Env.FAIR_ZLIB === '1') {
    // Local per-message adapter. Pass the decompressed UTF-8 through the ordinary text path.
    const Emit = WS.prototype.emit;
    WS.prototype.emit = function(Name, ...Args) {
        if (Name === 'message' && Args[1]) {
            Args[0] = inflateSync(Args[0], {maxOutputLength:65536});
            Args[1] = false;
        }
        return Emit.call(this,Name,...Args);
    };
}
const Settings = {intents:1793,rest:{api:Origin+'/api'},partials:[Partials.Message,Partials.Reaction]};
if (Env.FAIR_CLIENT === 'NoMessages') {
    Settings.makeCache = Options.cacheWithLimits({...Options.DefaultMakeCacheSettings,MessageManager:0});
}
const Bot = new Client(Settings);
const Ack = new WS(Env.FAIR_ACK);
const Now = () => Number(process.hrtime.bigint())/1e6;
const Times = new Float64Array(Count);
let Seen=0, Hash=0, Hits=0, Evictions=0;
const History = Array.from({length:4},()=>({Slots:[],ById:new Map(),N:0}));
function Deliver(At,Value) {
    Seen++;
    if (Seen>Warm) Times[Seen-Warm-1]=At;
    Hash=(Hash*131+Value)%1000000007;
    if (Seen%8===0) Ack.send(Seen+'/'+Hash);
}
Bot.on(Events.MessageCreate,M=>{
    const At=Now();
    if (M.content==='Finish') {
        Assert.equal(Seen,Count+Warm);
        for (let K=0;K<4;K++) {
            Assert.equal(History[K].ById.size,Capacity);
            Assert.equal(Bot.channels.cache.get(String(101+K)).messages.cache.size,Env.FAIR_CLIENT==='NoMessages'?0:200);
        }
        Ack.close(1000);
        void Bot.destroy();
        for(let I=0;I<Count;I+=32) console.log('[Bench:Received] '+Array.from(Times.subarray(I,I+32),T=>T.toFixed(6)).join(' '));
        console.log('[Bench:Cache] '+Hits+' '+Evictions+' '+Hash);
        console.log('[Bench:Done] '+Seen+' 0');
        return;
    }
    const Author=M.author.username, Channel=M.channel.id, File=M.attachments.first();
    const Filename=File.name, Size=File.size, Role=M.member.roles.cache.last().id;
    const Nick=M.member.nickname, Embed=M.embeds[0], Key=Number(Channel)-100;
    let Value=M.createdTimestamp%100000+Number(M.guildId)+Key+Size+Filename.length+Author.length+
        Nick.length+M.content.length+Embed.description.length+Embed.fields[0].value.length+
        Number(Role)+Number(M.author.id)+M.flags.bitfield;
    if(Capacity>0) {
        const Lane=History[Key-1], {Slots,ById:Map,N}=Lane;
        if(N>0) {
            const Last=Map.get(Slots[(N-1)%Capacity]);
            Value+=Last[1]%97;
            Hits++;
        }
        const Slot=N%Capacity;
        if(N>=Capacity) {
            const Old=Slots[Slot];
            Map.delete(Old);
            Assert(!Map.has(Old));
            Evictions++;
        }
        Map.set(M.id,[M.id,Value,Author,Channel,Filename,Nick,Role,M.content,Embed.description]);
        Slots[Slot]=M.id;
        Lane.N=N+1;
    }
    Deliver(At,Value);
});
Bot.on(Events.MessageReactionAdd,(R,U)=>{
    const At=Now();
    Deliver(At,Number(R.message.id)%100000+Number(U.id)+R.emoji.name.length);
});
Bot.on(Events.InteractionCreate,I=>{
    const At=Now();
    Deliver(At,Number(I.id)%100000+Number(I.user.id)+I.commandName.length+I.options.getString('query').length);
});
Bot.on(Events.PresenceUpdate,(_,P)=>{
    const At=Now();
    Deliver(At,Number(P.userId)+P.status.length+P.activities[0].name.length);
});
Bot.on(Events.Error,E=>{throw E});
Ack.once('open',()=>void Bot.login('local_test_only'));
