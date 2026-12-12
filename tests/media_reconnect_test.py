#!/usr/bin/env python3
"""Drop real encrypted UDP traffic without restarting engines or changing state."""
from runtime_test import *
import select

class Link:
    def __init__(self, targets):
        self.targets=targets;self.drop=False;self.closed=False;self.error=None
        self.sockets=[socket.socket(socket.AF_INET,socket.SOCK_DGRAM) for _ in targets]
        for s in self.sockets:s.bind(('127.0.0.1',0))
        self.ports=[s.getsockname()[1] for s in self.sockets]
        self.worker=threading.Thread(target=self.forward,daemon=True);self.worker.start()
    def forward(self):
        try:self.forward_packets()
        except Exception as error:self.error=error
    def forward_packets(self):
        while not self.closed:
            for s in select.select(self.sockets,[],[],.05)[0]:
                try:data,_=s.recvfrom(2048)
                except ConnectionResetError:
                    # Windows reports ICMP from a peer that just closed its UDP
                    # port here. It is not a failure of this forwarding socket.
                    continue
                side=self.sockets.index(s)
                if not self.drop:self.sockets[1-side].sendto(data,('127.0.0.1',self.targets[1-side]))
    def close(self):
        self.closed=True;self.worker.join(timeout=2)
        for s in self.sockets:s.close()
        if self.error:raise RuntimeError('Packet relay failed') from self.error

with tempfile.TemporaryDirectory(prefix='san-audisco-media-reconnect-') as tmp:
    root=Path(tmp);key=root/'pair.key';key.write_text(secrets.token_hex(32)+'\n');key.chmod(0o600)
    ports=[free_port(),free_port()];link=Link(ports);peers=[]
    try:
        for i,prefix in enumerate(('win','mac')):
            cfg=root/(prefix+'.conf')
            cfg.write_text(f'slot={i}\nkey_file={key}\npeer=127.0.0.1\nport={ports[i]}\npeer_port={link.ports[i]}\nplayback_input={prefix}-playback\nphysical_microphone={prefix}-mic\nheadphones_output={prefix}-headphones\nmicrophone_output={prefix}-mic-sink\n')
            peers.append(Peer(str(Path(sys.argv[1]).resolve()),cfg,root/(prefix+'.jsonl')))
        controller=EngineControlDriver(peers)
        wait_for(lambda:all(p.latest().get('synchronized') for p in peers),'initial audio')
        for hub in (0,1):
            for muted in (False,True):
                controller.change(f'primary {hub}')
                controller.change(f'mute {int(muted)}')
                wait_for(lambda:all(p.latest().get('synchronized') and p.latest().get('muted')==muted for p in peers),'selected state')
                before=controller.frame();link.drop=True
                wait_for(lambda:all(not p.latest().get('connected',True) and p.latest().get('muted') for p in peers),'transport expiry gates microphone')
                link.drop=False;restored=time.time()
                wait_for(lambda:all(p.latest().get('connected') and p.latest().get('synchronized') and p.latest().get('muted')==muted for p in peers),'automatic media recovery',timeout=12)
                assert controller.frame()==before,'Test changed settings during reconnect'
                for p in peers:
                    assert p.latest()['settings_revision']==controller.revision
                    assert p.latest()['authority_epoch']==controller.epoch
                wait_for(lambda:all(metric_check(p,prefix+'-mic-sink',restored,silent=muted,present=() if muted else (3,)) for p,prefix in zip(peers,('win','mac'))),'recovered PCM microphone state')
                print('PASS packet-loss recovery with Output Hub',hub,'and microphone',('muted' if muted else 'unmuted'),flush=True)
    except Exception:
        for p in peers:print('DIAGNOSTIC',p.latest(),p.errors[-8:],file=sys.stderr)
        raise
    finally:
        link.drop=False
        link.close()
        for p in peers:p.stop()
