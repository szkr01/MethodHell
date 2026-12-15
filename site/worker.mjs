import {run} from './engine.mjs';
self.onmessage = ({data}) => {
    const started = performance.now();
    const result = run(data.source, data.input, data.libraries);
    self.postMessage({...result, elapsed: performance.now()-started});
};
