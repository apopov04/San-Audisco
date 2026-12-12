#!/usr/bin/env python3
"""Exercise durable mute state and physical-output cues with two real agents.

Only audio hardware is synthetic. Killing/reopening one agent exercises actual
room expiry, stopped media processes, saved settings and authenticated recovery.
"""
from agent_test_support import *

def diagnostics(x):return x.state()['diagnostics']
def sound_count(x):return diagnostics(x).get('connection_sound_count',0)
def synchronized(instances):return all(diagnostics(x).get('synchronized') for x in instances)

def settings_confirmed(hub, other):
    # Media may already be synchronized while a mute update is still in flight.
    peer = other.state()
    local = hub.state()
    return (peer['shared_ready'] and local['shared_ready']
            and peer['settings_revision'] == local['settings_revision']
            and peer['settings'] == local['settings'])

with tempfile.TemporaryDirectory(prefix='san-audisco-reconnect-') as temp:
    root=pathlib.Path(temp);instances=[]
    try:
        ap,bp,am,bm=port(),port(),port(),port()
        for directory,identity in [('a','1'*32),('b','2'*32)]:
            path=root/directory;path.mkdir()
            (path/'state.json').write_text(json.dumps({'version':3,'device_id':identity}))
        a=Instance(root/'a','windows',ap,am,bp);instances.append(a)
        b=Instance(root/'b','mac',bp,bm,ap);instances.append(b)
        made=a.call('create');assert made['ok'],made
        assert b.call('join',code=made['state']['invite_code'],address=f'127.0.0.1:{ap}')['ok']
        wait(lambda:all(x.state()['shared_ready'] for x in instances),'paired state')
        assert all(x.state()['settings']['mute']==1 for x in instances),'Fresh rooms should still start muted'
        assert all(sound_count(x)==0 for x in instances),'Pairing without audio should not sound'
        assert a.call('start')['ok']
        wait(lambda:synchronized(instances),'first audio')
        wait(lambda:sound_count(a)==1,'first Output Hub connect cue')
        assert sound_count(b)==0,'Satellite played a cue'
        for hub,other in ((a,b),(b,a)):
            result=a.call('set_role',role='output',device_id=hub.state()['device_id'])
            assert result['ok'],result
            wait(lambda:all(x.state()['shared_ready'] and not x.state()['handover_active'] and x.state()['hub_device_id']==hub.state()['device_id'] for x in instances),'output handover')
            wait(lambda:synchronized(instances),'handover media')
            wait(lambda:diagnostics(hub).get('connection_sound')=='connected','new hub ready cue')
            # Give the cue observer time to arm on the selected Output Hub.
            time.sleep(.5)
            for muted in (False,True):
                assert hub.call('control',key='mute',value=int(muted))['ok']
                # Preserve destination-specific mute/deafen too, independently
                # of the room's global microphone state.
                assert hub.call('control',device_id=other.state()['device_id'],key='mute',value=1)['ok']
                wait(lambda:settings_confirmed(hub,other),'mute settings confirmed before disconnect')
                wait(lambda:all(x.state()['settings']['mute']==int(muted) and diagnostics(x).get('muted')==muted for x in instances),'requested microphone state')
                before=hub.state()['settings'];count=sound_count(hub)
                other.process.kill();other.process.wait(timeout=5)
                wait(lambda:not hub.state()['connected'],'room disconnect',seconds=20)
                wait(lambda:sound_count(hub)==count+1,'one disconnect cue')
                assert diagnostics(hub)['connection_sound']=='disconnected'
                assert hub.state()['settings']==before,'Disconnect changed chosen mute or mix state'
                time.sleep(.5);assert sound_count(hub)==count+1,'Repeated offline cues'
                other.start()
                wait(lambda:all(x.state()['connected'] and x.state()['shared_ready'] for x in instances),'remembered room',seconds=20)
                wait(lambda:synchronized(instances),'automatic audio recovery',seconds=20)
                wait(lambda:all(diagnostics(x).get('muted')==muted for x in instances),'restored effective microphone state')
                wait(lambda:sound_count(hub)==count+2,'reconnect cue after audio ready')
                assert diagnostics(hub)['connection_sound']=='connected'
                assert sound_count(other)==0,'Satellite played a recovery cue'
                for x in instances:
                    state=x.state();assert state['settings']==before,'Reconnect changed the selected settings'
                    assert diagnostics(x)['muted']==muted,'Effective mute did not recover'
                    assert not diagnostics(x).get('connection_sound_error'),diagnostics(x)
                if not muted:
                    wait(lambda:diagnostics(hub).get('microphone_delivery_level',0)>.01,'audible microphone after automatic recovery')
                print('PASS Output Hub',hub.platform,'restores',('muted' if muted else 'unmuted'),'with one disconnect/reconnect cue',flush=True)
                assert hub.call('control',device_id=other.state()['device_id'],key='mute',value=0)['ok']
                wait(lambda:settings_confirmed(hub,other),'destination unmute confirmed before next action')
        count=sound_count(b)
        assert a.call('stop')['ok']
        wait(lambda:all(not x.state()['running'] and not x.state()['wanted_running'] for x in instances),'explicit stop')
        time.sleep(.4);assert sound_count(b)==count,'Stop sounded like a network failure'
        print('PASS intentional room Stop is silent',flush=True)
    except Exception:
        for x in instances:
            try:print(x.platform,json.dumps(x.state(),indent=2),file=sys.stderr)
            except Exception:pass
            print((x.root/'server.log').read_text(),file=sys.stderr)
        raise
    finally:
        for x in instances:x.close()
