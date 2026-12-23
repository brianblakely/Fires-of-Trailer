"""Rebuild or verify the entire game bank from recorded ElevenLabs MCP takes."""
import argparse
import hashlib
import json
import re
import subprocess
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--check", action="store_true", help="verify local provenance and PCM without writing")
check = parser.parse_args().check
source = Path("assets/audio/ElevenLabs")
out = Path("Content/Mix")
manifest = json.loads((source / "manifest.json").read_text())
if manifest.get("mcp_server") != "elevenlabs":
    raise SystemExit("The audio manifest must identify the ElevenLabs MCP server.")

required = {"Score", "Prelude", "Storm", "Afterburner", "Rifle", "Detonation", "Shrapnel",
            "Deflect", "Launch", "Capacitor", "Stomp", "Hammer"}
takes = {}
for take in manifest["samples"]:
    if any(not str(take.get(k) or "").strip() for k in ("source", "name", "generation", "model", "prompt")):
        raise SystemExit("Incomplete ElevenLabs MCP provenance in manifest.json")
    name = take["name"]
    master = source / take["source"]
    if name in takes or not name.isidentifier() or not master.is_file() or master.resolve().parent != source.resolve():
        raise SystemExit(f"Invalid or duplicate ElevenLabs master for {name}")
    takes[name] = take
if required - takes.keys():
    raise SystemExit(f"Missing ElevenLabs recordings: {sorted(required - takes.keys())}")

# Both interface cues are short cuts of recorded mechanical events.
ui = {
    "Acquired": ("Capacitor", "highpass=f=650,asetrate=34000,atrim=duration=0.25,afade=t=out:st=0.125:d=0.125"),
    "Fault": ("Shrapnel", "lowpass=f=870,asetrate=17200,atrim=duration=0.34,afade=t=out:st=0.17:d=0.17"),
}
if takes.keys() & ui.keys():
    raise SystemExit("A derived cue cannot override a master.")
lines = {name:take for name,take in takes.items() if name.startswith("VO")}
mandatory = {f"VO{kind}{i}" for kind,count in (("Job",40),("Paid",40),("Memory",7),("Leave",3)) for i in range(count)}
mandatory |= {"VO"+key for key in "Inbound LastWave Recorder Ambush ShieldDown Critical Rebuild Chief Captain Marshal Refit Pilot".split()}
mandatory |= {f"VO{key}{i}" for key,n in (("Greet",6),("Talk",6),("SOS",3)) for i in range(n)}
mandatory |= {"VO"+key for key in "War Victory Hunt Escaped Rescue LostSignal Tracked Raid".split()}
mandatory |= {"VO"+key for key in (
    "PoserOrder PoserFire PoserClear PoserDown Greet9 Greet10 Greet11 Greet12 "
    "AirOut AirBack Beds Tax Debt Bounty Hush").split()}
topics = ("Gloves Laugh Rent Winter Repeat Broadcast Fare Reservoir Owed Salute Cap Orders "
          "Price Seed Warrant Lights Lamps Poser Road Paint Edge Tags Reed Names Return Wire "
          "Call Six Hear Clock Wage Chute Handle").split()
mandatory |= {"VO"+kind+key for kind in ("Ask","Reply") for key in topics}
if lines.keys()!=mandatory:
    raise SystemExit(f"Dialogue bank mismatch: {mandatory ^ lines.keys()}")
captions = []
for name,take in lines.items():
    actor=manifest["cast"][take["person"]]
    if actor["id"]!=take["voice_id"] or hashlib.sha256((source/take["source"]).read_bytes()).hexdigest()!=take["sha256"]:
        raise SystemExit(f"Voice or master mismatch for {name}")
    text=re.sub(r"\[[^\]]+\]\s*", "", take["prompt"]).strip()
    captions.append("\t".join([name[2:],take["person"],text]))
# Both sides of in-person conversations are clean, including the pilot's
# questions. Poser's road calls and other in-flight exchanges use the receiver.
clean = ("VOMemory","VOLeave","VOGreet","VOTalk","VOAsk","VOReply")
radio = {"Air"+name[2:]:name for name in lines if not name.startswith(clean)}
expected = set(takes) | set(ui) | set(radio)
if not check:
    out.mkdir(parents=True, exist_ok=True)
allowed={out/(key+".pcm") for key in expected}
script=out/"Dialogue.tsv"
unknown = [str(p) for p in out.glob("**/*") if p.is_file() and p not in allowed and p!=script]
if unknown:
    raise SystemExit(f"Unregistered audio in Content/Mix: {unknown}")

def emit(path,pcm):
    if check:
        if not path.is_file() or path.read_bytes() != pcm:
            raise SystemExit(f"{path} differs from its ElevenLabs recipe. Run python scripts/audio.py")
    else:
        path.write_bytes(pcm)

emit(script, ("\n".join(captions)+"\n").encode())

def render(key):
    master, effect = ui.get(key, (key, "anull"))
    if key == "Prelude":
        effect = "atrim=duration=47,afade=t=out:st=44.5:d=2.5"
    if key in radio or key in lines:
        master = radio.get(key,key)
        effect = "highpass=f=76"
        if key in radio:
            # Transmitter mic band, presence peak, squeezed dynamics and a
            # saturating preamp followed by the receiver's low-pass filter.
            effect += (",highpass=f=330,equalizer=f=1850:t=q:w=1.25:g=5,"
                       "acompressor=threshold=0.043:ratio=6:attack=3:release=82:makeup=5,"
                       "asoftclip=type=tanh:threshold=0.47:output=1,lowpass=f=3550:p=2,lowpass=f=3950")
        effect += ",loudnorm=I=-17:TP=-2:LRA=8,aresample=24000,afade=t=in:d=0.003"
    take = takes[master]
    channels = 2 if key in ("Prelude", "Score") else 1
    cmd = ["ffmpeg", "-nostdin", "-v", "error", "-ss", str(take["start"]), "-i", str(source / take["source"]),
           "-map", "0:a:0", "-af", "highpass=f=24,aresample=24000," + effect, "-ar", "24000",
           "-ac", str(channels), "-f", "s16le", "pipe:1"]
    pcm = subprocess.check_output(cmd)
    if len(pcm)<480 or not any(pcm):
        raise SystemExit(f"Empty ElevenLabs take for {key}")
    return pcm

# Receiver key-in and release use two short gated cuts of recorded metal
# debris. Both are part of the radio PCM, never the clean menu / story stem.
debris = array("h",render("Shrapnel"))
def squelch(start,size):
    cut=debris[start:start+size]
    scale=2450/max(1,max(map(abs,cut)))
    return array("h",(int(x*scale*min(i/50,(size-i)/360,1)) for i,x in enumerate(cut))).tobytes()
key_in,key_out=squelch(800,960),squelch(2200,1730)

def prepare(key):
    pcm = render(key)
    if key in radio:
        pcm=key_in+pcm+key_out
    emit(out/(key+".pcm"),pcm)

with ThreadPoolExecutor(5) as pool:
    list(pool.map(prepare, sorted(expected)))
print(f"ElevenLabs MCP | {len(takes)} masters, {len(ui)} derived UI cues, {len(radio)} radio cuts | {'verified' if check else 'prepared'}")
