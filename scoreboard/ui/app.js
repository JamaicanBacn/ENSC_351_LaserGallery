'use strict';

const $ = id => document.getElementById(id);
const developer = $('developer');
const actions = ['begin', 'again', 'home'];
const stageLabels = {
    preparing: () => 'Preparing the gallery…',
    activating: target => `Preparing target ${target}…`,
    active: target => `Target ${target} is active`,
    settling: target => `Target ${target} is finishing`,
    gap: target => `Next up: target ${target}`,
    finishing: () => 'Finishing the game…'
};

let pending = false;
let phase;
let volume;
let volumeTimer;
let received = false;
let lastHits;
let requestRevision = 0;

function renderTargetResults(hits) {
    const next = hits.join(',');
    if (next === lastHits) return;
    lastHits = next;
    $('hit-summary').textContent = `Hits: ${hits.reduce((total, hit) => total + hit, 0)} of ${hits.length} targets`;
    $('target-results').replaceChildren(...hits.map((hit, index) => {
        const card = document.createElement('div');
        card.className = 'target-card';
        const count = document.createElement('strong');
        count.textContent = hit;
        const label = document.createElement('small');
        label.textContent = `TARGET ${index + 1}`;
        card.append(count, label);
        return card;
    }));
}

function render(state) {
    const previousPhase = phase;
    phase = state.phase;
    for (const name of ['ready', 'playing', 'finished']) {
        $(name).hidden = name !== phase;
    }

    const p1 = state.player1.padStart(4, '0');
    const p2 = state.player2.padStart(4, '0');
    if ($('score-one').textContent !== p1) $('score-one').textContent = $('final-one').textContent = p1;
    if ($('score-two').textContent !== p2) $('score-two').textContent = $('final-two').textContent = p2;
    renderTargetResults(state.target_hits);

    const timed = state.window_ms > 0 && !state.ending;
    const seconds = Math.ceil(state.remaining_ms / 1000);
    $('time').textContent = timed ? `0:${String(seconds).padStart(2, '0')}` : '–';
    $('timer-label').textContent = state.stage === 'gap' ? 'NEXT TARGET' : 'TIME';
    $('time-fill').style.width = timed ? `${100 * state.remaining_ms / state.window_ms}%` : '0%';
    const track = document.querySelector('.time-track');
    track.setAttribute('aria-valuemax', Math.ceil(state.window_ms / 1000));
    track.setAttribute('aria-valuenow', timed ? seconds : 0);
    $('game-hint').textContent = state.ending ? 'Ending game…' : stageLabels[state.stage](state.target);
    $('playing').classList.toggle('urgent', timed && state.stage === 'active' && seconds <= 2);
    $('end-game').disabled = pending || phase !== 'playing' || state.ending;
    $('ir-debug').textContent = [
        state.ending ? 'Ending game…' : stageLabels[state.stage](state.target),
        state.volume < 0 ? '' : `ALSA volume: ${state.volume}%`
    ].filter(Boolean).join('\n');

    if (state.volume >= 0 && volume >= 0 && volume !== state.volume) {
        $('volume-value').textContent = `${state.volume}%`;
        $('volume-fill').style.width = `${state.volume}%`;
        $('volume-overlay').hidden = false;
        clearTimeout(volumeTimer);
        volumeTimer = setTimeout(() => { $('volume-overlay').hidden = true; }, 2500);
    }
    volume = state.volume;

    if (previousPhase && previousPhase !== phase && !developer.open) {
        const focus = {ready: 'begin', playing: 'time', finished: 'again'};
        $(focus[phase]).focus({preventScroll: true});
    }
    $('error').textContent = state.error;
    $('error').hidden = !state.error;
}

async function request(path, method = 'GET') {
    const revision = ++requestRevision;
    const response = await fetch(path, {method, cache: 'no-store', signal: AbortSignal.timeout(3000)});
    if (!response.ok) throw new Error(`Game server returned ${response.status}`);
    const state = await response.json();
    if (revision === requestRevision) {
        received = true;
        render(state);
        $('connection').textContent = 'GAME SERVER ONLINE';
    }
    return state;
}

function disconnected() {
    received = false;
    $('connection').textContent = 'GAME SERVER OFFLINE';
    $('error').textContent = 'Connection lost. Reconnecting to the game…';
    $('error').hidden = false;
    $('end-game').disabled = true;
}

function enableActions() {
    for (const id of actions) $(id).disabled = pending || !received;
}

async function action(name) {
    if (pending || !received) return;
    pending = true;
    enableActions();
    $('end-game').disabled = true;
    try {
        const state = await request(`/api/${name}`, 'POST');
        if (name === 'end') developer.close();
        $('end-game').disabled = state.phase !== 'playing' || state.ending;
    } catch {
        disconnected();
    } finally {
        pending = false;
        enableActions();
    }
}

$('settings').onclick = () => developer.showModal();
$('close-developer').onclick = () => developer.close();
$('begin').onclick = $('again').onclick = () => action('start');
$('home').onclick = () => action('reset');
$('end-game').onclick = () => action('end');

async function poll() {
    if (!pending) {
        try {
            await request('/api/state');
        } catch {
            disconnected();
        }
        enableActions();
    }
    setTimeout(poll, 150);
}

enableActions();
poll();
