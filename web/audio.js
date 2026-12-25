// All sound is synthesised here from noise and simple tones, so there are no audio files. The game
// decides what is heard: read() returns its SoundState (gameplay/include/frontier/gameplay/game.h)
// as an array of levels and event counters, in this order.
export const SOUND_SLOTS = 23;
const [WIND, RAIN, RIVER, NIGHT, FIRE, SWIM, STEPS, HOOVES, THUNDER, PROGRESS, TALK, WHISTLE,
  SHOT, GANG_SHOT, BLAST, BREAK, HURT, RELOAD, TENSION, RUMBLE, TRAIN, HORN,
  SQUEAL] = Array(SOUND_SLOTS).keys();

function noiseBuffer(context, seconds, brown) {
  const buffer = context.createBuffer(1, Math.floor(context.sampleRate * seconds), context.sampleRate);
  const data = buffer.getChannelData(0);
  let last = 0;
  for (let i = 0; i < data.length; i += 1) {
    const white = Math.random() * 2 - 1;
    last = brown ? (last + 0.02 * white) / 1.02 : white;
    data[i] = brown ? last * 3.5 : last;
  }
  return buffer;
}

export function createAudio(read) {
  let context = null;
  let master = null;
  let white = null;
  let brown = null;
  let previous = null;
  let muted = false;
  const loops = {};

  function filtered(type, frequency, q = 0.7) {
    const filter = context.createBiquadFilter();
    filter.type = type;
    filter.frequency.value = frequency;
    filter.Q.value = q;
    return filter;
  }

  /** An endless noise layer whose volume follows the game. */
  function loop(name, buffer, ...filters) {
    const source = context.createBufferSource();
    source.buffer = buffer;
    source.loop = true;
    const gain = context.createGain();
    gain.gain.value = 0;
    [source, ...filters, gain, master].reduce((from, to) => { from.connect(to); return to; });
    source.start(0, Math.random() * buffer.duration);
    loops[name] = { gain: gain.gain, filter: filters[0] };
  }

  function burst(buffer, type, frequency, volume, attack, decay, delay = 0) {
    const at = context.currentTime + delay;
    const source = context.createBufferSource();
    source.buffer = buffer;
    const filter = filtered(type, frequency);
    const gain = context.createGain();
    gain.gain.setValueAtTime(0.0001, at);
    gain.gain.exponentialRampToValueAtTime(volume, at + attack);
    gain.gain.exponentialRampToValueAtTime(0.0001, at + attack + decay);
    source.connect(filter).connect(gain).connect(master);
    source.start(at, Math.random());
    source.stop(at + attack + decay + 0.05);
  }

  function tone(frequency, volume, decay, delay = 0, type = 'triangle', slide = 1) {
    const at = context.currentTime + delay;
    const source = context.createOscillator();
    source.type = type;
    source.frequency.setValueAtTime(frequency, at);
    source.frequency.exponentialRampToValueAtTime(frequency * slide, at + decay);
    const gain = context.createGain();
    gain.gain.setValueAtTime(0.0001, at);
    gain.gain.exponentialRampToValueAtTime(volume, at + 0.012);
    gain.gain.exponentialRampToValueAtTime(0.0001, at + decay);
    source.connect(gain).connect(master);
    source.start(at);
    source.stop(at + decay + 0.05);
  }

  const events = {
    [STEPS]: () => burst(brown, 'lowpass', 520 + Math.random() * 260, 0.30, 0.006, 0.10),
    [HOOVES]: () => {
      burst(brown, 'lowpass', 340 + Math.random() * 120, 0.55, 0.004, 0.09);
      burst(brown, 'lowpass', 420 + Math.random() * 120, 0.35, 0.004, 0.08, 0.09);
    },
    [THUNDER]: () => {
      burst(brown, 'lowpass', 180, 0.9, 0.05, 3.2);
      burst(brown, 'lowpass', 90, 0.7, 0.6, 3.6, 0.3);
    },
    [PROGRESS]: () => [293.7, 370, 440, 587.3].forEach((f, i) => tone(f, 0.16, 1.5, i * 0.13)),
    [TALK]: () => burst(brown, 'bandpass', 380 + Math.random() * 160, 0.22, 0.01, 0.12),
    [SHOT]: () => {
      burst(white, 'lowpass', 5200, 0.85, 0.001, 0.09);
      burst(brown, 'lowpass', 420, 1.0, 0.002, 0.28);
      burst(brown, 'bandpass', 700, 0.22, 0.03, 1.1, 0.12); // Off the hills.
    },
    [GANG_SHOT]: () => {
      burst(white, 'bandpass', 1500 + Math.random() * 700, 0.42, 0.001, 0.08);
      burst(brown, 'lowpass', 360, 0.50, 0.003, 0.26);
      burst(brown, 'bandpass', 600, 0.12, 0.04, 0.9, 0.16);
    },
    [BLAST]: () => {
      burst(white, 'lowpass', 1400, 0.9, 0.002, 0.35);
      burst(brown, 'lowpass', 140, 1.2, 0.004, 1.6);
      burst(brown, 'lowpass', 260, 0.5, 0.15, 2.8, 0.25);
      tone(62, 0.8, 0.9, 0, 'sine', 0.45);
    },
    [BREAK]: () => {
      for (let i = 0; i < 4; i += 1) {
        burst(white, 'bandpass', 700 + Math.random() * 1500, 0.30, 0.001, 0.05, i * 0.03 * Math.random());
      }
      tone(190, 0.14, 0.10, 0, 'square', 0.6);
    },
    [HURT]: () => {
      burst(brown, 'lowpass', 260, 0.75, 0.003, 0.16);
      tone(110, 0.22, 0.22, 0, 'sine', 0.6);
    },
    [RELOAD]: () => {
      for (let i = 0; i < 6; i += 1) burst(white, 'highpass', 3400, 0.10, 0.001, 0.02, 0.2 + i * 0.22);
      burst(white, 'bandpass', 2100, 0.24, 0.001, 0.04, 1.6);
    },
    [HORN]: () => {
      // Two pulls on the cord, each a chord of three pipes.
      for (const [delay, length] of [[0, 0.7], [0.85, 1.9]]) {
        [523, 622, 784].forEach((pitch) => tone(pitch, 0.11, length, delay, 'triangle', 0.97));
        burst(white, 'bandpass', 2600, 0.10, 0.03, length, delay);
      }
    },
    [WHISTLE]: () => { tone(1250, 0.10, 0.22, 0, 'sine', 1.5); tone(1900, 0.10, 0.34, 0.24, 'sine', 0.72); },
  };

  let nextPluck = 6;
  let nextCricket = 0;
  let nextBeat = 0;
  let nextChuff = 0;
  /** Sparse plucked notes and night insects, chosen here because they carry no meaning. */
  function ambience(sound) {
    const now = context.currentTime;
    if (sound[TENSION] > 0.5) {
      // A drum and a low string for as long as the fight lasts.
      if (now > nextBeat) {
        [0, 0.21, 0.42].forEach((delay, i) => tone(i ? 74 : 58, i ? 0.16 : 0.34, 0.16, delay, 'sine', 0.6));
        tone(Math.random() < 0.7 ? 73.4 : 77.8, 0.07, 0.8, 0, 'sawtooth');
        nextBeat = now + 0.84;
      }
      nextPluck = now + 6;
    } else if (now > nextPluck) {
      const scale = [146.8, 174.6, 196, 220, 261.6, 293.7];
      const notes = 2 + Math.floor(Math.random() * 3);
      for (let i = 0; i < notes; i += 1) {
        tone(scale[Math.floor(Math.random() * scale.length)], 0.055, 2.6, i * (0.32 + Math.random() * 0.2));
      }
      nextPluck = now + 9 + Math.random() * 16;
    }
    if (sound[TRAIN] > 0.02 && now > nextChuff) {
      burst(white, 'bandpass', 520 + Math.random() * 160, 0.55 * sound[TRAIN], 0.012, 0.13);
      burst(brown, 'lowpass', 220, 0.7 * sound[TRAIN], 0.006, 0.16);
      nextChuff = now + 0.25 + 0.35 * (1 - sound[TRAIN]);
    }
    if (sound[NIGHT] > 0.5 && now > nextCricket) {
      const pitch = 4100 + Math.random() * 500;
      for (let i = 0; i < 3; i += 1) tone(pitch, 0.012, 0.05, i * 0.07, 'sine');
      nextCricket = now + 0.5 + Math.random() * 1.3;
    }
  }

  function update() {
    const sound = read();
    const now = context.currentTime;
    const set = (name, level) => loops[name].gain.setTargetAtTime(level, now, 0.4);
    const gust = 0.7 + 0.3 * Math.sin(now * 0.37) * Math.sin(now * 0.11 + 1);
    set('wind', 0.16 * sound[WIND] * gust);
    loops.wind.filter.frequency.setTargetAtTime(260 + 420 * sound[WIND] * gust, now, 0.6);
    set('rain', 0.10 * sound[RAIN]);
    set('river', 0.13 * sound[RIVER] + 0.12 * sound[SWIM]);
    set('fire', 0.05 * sound[FIRE]);
    set('rumble', Math.max(0.95 * sound[RUMBLE], 0.42 * sound[TRAIN]));
    set('squeal', 0.10 * sound[SQUEAL]);
    if (sound[FIRE] > 0.1 && Math.random() < 0.12 * sound[FIRE]) {
      burst(white, 'highpass', 1800, 0.05 + Math.random() * 0.08, 0.002, 0.03);
    }
    for (const [index, play] of Object.entries(events)) {
      // A large jump means the game was restored, not that a hundred things happened.
      const change = previous ? sound[index] - previous[index] : 0;
      if (change > 0 && change < 5) play();
    }
    ambience(sound);
    previous = sound;
  }

  return {
    /** Browsers allow sound only after the person has interacted with the page. */
    start() {
      if (context || !globalThis.AudioContext) return;
      context = new AudioContext();
      master = context.createGain();
      master.gain.value = muted ? 0 : 0.8;
      const limiter = context.createDynamicsCompressor();
      master.connect(limiter).connect(context.destination);
      white = noiseBuffer(context, 3, false);
      brown = noiseBuffer(context, 5, true);
      loop('wind', brown, filtered('lowpass', 400));
      loop('rain', white, filtered('highpass', 1300), filtered('lowpass', 7000));
      loop('river', brown, filtered('bandpass', 620, 0.4));
      loop('fire', brown, filtered('lowpass', 900));
      loop('rumble', brown, filtered('lowpass', 150));
      loop('squeal', white, filtered('bandpass', 3100, 14));
      const frame = () => {
        if (context.state === 'running') update();
        requestAnimationFrame(frame);
      };
      frame();
      document.addEventListener('visibilitychange', () => {
        const change = document.hidden ? context.suspend() : context.resume();
        change.catch(() => {}); // Rejected when the page is closing, which is fine.
      });
    },
    toggleMute() {
      muted = !muted;
      if (context) master.gain.setTargetAtTime(muted ? 0 : 0.8, context.currentTime, 0.05);
      return muted;
    },
    state: () => context?.state ?? 'off',
  };
}
