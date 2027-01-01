#!/usr/bin/env python3
"""Install an opt-in, small desktop handoff patch against the pinned Con source."""
import pathlib,subprocess,sys
pin="7910b0686a4e4bf3e82febc035724fe82453a4b2"
repo=pathlib.Path(sys.argv[1]).resolve()
assert subprocess.check_output(["git","-C",str(repo),"rev-parse","HEAD"],text=True).strip()==pin
p=repo/"Sources/SoleLogic/AppModel.swift"
s=p.read_text()
old="""                        player.connectCloud(stream)
                        if player.hasControls { watchTrophies() }"""
new="""                        #if os(Linux) || os(macOS)
                        if ProcessInfo.processInfo.environment["CON_NX2_HELPER"] != nil {
                            try await NX2Handoff.send(stream.slot)
                            cloudStatus = "Session sent to Switch 2."
                            return
                        }
                        #endif
                        player.connectCloud(stream)
                        if player.hasControls { watchTrophies() }"""
assert s.count(old)==1
p.write_text(s.replace(old,new))
source=pathlib.Path(__file__).with_name("NX2Handoff.swift")
(repo/"Sources/SoleLogic/NX2Handoff.swift").write_bytes(source.read_bytes())
print("Applied opt-in desktop handoff patch; build Con using upstream instructions.")
