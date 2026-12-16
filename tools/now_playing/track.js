#!/usr/bin/osascript -l JavaScript
// Prints the Mac's current track as "<title>|<artist>\n" every few seconds.
// This is not part of main.swift because macOS only lets Apple-signed programs,
// such as osascript, read the current track.
// Run with --test to check the formatting.
//
// ponytail: MediaRemote is a private framework, so a macOS update can break
// this. If it does, the pad falls back to "Nothing playing".

ObjC.import('Foundation');

const POLL_SECONDS = 2;

// The firmware drops lines over 63 characters: 40 + "|" + 22.
const TITLE_MAX = 40;
const ARTIST_MAX = 22;

// The pad's font is ASCII only, and "|" separates the fields.
function clean(text, max) {
    const ascii = $(text || '').stringByApplyingTransformReverse('Any-Latin; Latin-ASCII', false).js;
    return ascii.replace(/\|/g, '/').replace(/[^ -~]/g, ' ').replace(/ +/g, ' ').trim().slice(0, max);
}

function format(title, artist) {
    // YouTube's auto-generated music channels are named "<artist> - Topic".
    const name = (artist || '').replace(/ - Topic$/, '');
    return `${clean(title, TITLE_MAX) || 'Nothing playing'}|${clean(name, ARTIST_MAX)}`;
}

function currentTrack() {
    const item = $.NSClassFromString('MRNowPlayingRequest').localNowPlayingItem;
    if (item.isNil()) return format();
    const field = name =>
        ObjC.unwrap(item.nowPlayingInfo.objectForKey('kMRMediaRemoteNowPlayingInfo' + name));
    return format(field('Title'), field('Artist'));
}

function test() {
    const check = (got, want) => {
        if (got !== want) throw new Error(`got ${got}, want ${want}`);
    };
    check(format(), 'Nothing playing|');
    check(format('Canción | del Mariachi', undefined), 'Cancion / del Mariachi|');
    check(format('Don’t Stop 🎉', 'Beyoncé'), "Don't Stop|Beyonce");
    check(format('Thinking of a Place', 'The War On Drugs - Topic'), 'Thinking of a Place|The War On Drugs');
    check(format('x'.repeat(99), 'y'.repeat(99)).length, 63);
    return 'ok';
}

function run(argv) {
    if (argv[0] === '--test') return test();

    $.NSBundle.bundleWithPath('/System/Library/PrivateFrameworks/MediaRemote.framework/').load;
    const stdout = $.NSFileHandle.fileHandleWithStandardOutput;
    while (true) {
        stdout.writeData($(currentTrack() + '\n').dataUsingEncoding($.NSUTF8StringEncoding));
        delay(POLL_SECONDS);
    }
}
