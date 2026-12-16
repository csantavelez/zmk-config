#!/usr/bin/osascript -l JavaScript
// Mirrors the Mac's current track to the macro pad as "<title>|<artist>\n".
// Run with --test to check the formatting.
//
// ponytail: MediaRemote is a private framework, so a macOS update can break
// this. If it does, the pad falls back to "Nothing playing".

ObjC.import('Foundation');

const POLL_SECONDS = 2;

// The firmware drops lines over 63 characters: 40 + "|" + 22.
const TITLE_MAX = 40;
const ARTIST_MAX = 22;

// Looked up by USB name so other boards never get written to.
const SEND = `port=$(ioreg -r -n "Claude Pad" -l | sed -n 's/.*"IOCalloutDevice" = "\\(.*\\)"/\\1/p' | head -1)
[ -z "$port" ] || printf '%s\\n' "$LINE" > "$port"`;

// The pad's font is ASCII only, and "|" separates the fields.
function clean(text, max) {
    const ascii = $(text || '').stringByApplyingTransformReverse('Any-Latin; Latin-ASCII', false).js;
    return ascii.replace(/\|/g, '/').replace(/[^ -~]/g, ' ').replace(/ +/g, ' ').trim().slice(0, max);
}

function format(title, artist) {
    return `${clean(title, TITLE_MAX) || 'Nothing playing'}|${clean(artist, ARTIST_MAX)}`;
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
    check(format('x'.repeat(99), 'y'.repeat(99)).length, 63);
    return 'ok';
}

function run(argv) {
    if (argv[0] === '--test') return test();

    $.NSBundle.bundleWithPath('/System/Library/PrivateFrameworks/MediaRemote.framework/').load;
    const app = Application.currentApplication();
    app.includeStandardAdditions = true;

    // Resent every time, so a replugged pad catches up; it ignores repeats.
    while (true) {
        try {
            const line = currentTrack();
            if (argv[0] === '--print') console.log(line);
            else app.doShellScript(`LINE='${line.replace(/'/g, "'\\''")}'\n${SEND}`);
        } catch (err) {
            console.log(err); // e.g. unplugged mid-write; try again next time
        }
        delay(POLL_SECONDS);
    }
}
