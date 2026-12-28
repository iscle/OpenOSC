import assert from "node:assert/strict";
import {test} from "node:test";
import {testCard, video} from "./signals.mjs";

test("grey bars without hum need no carrier or mains sine", t => {
    const sine = t.mock.method(Math, "sin");
    const plain = video({samples: 2048});
    assert.equal(sine.mock.callCount(), 0);
    for (const options of [{colour: 0.25}, {hum: 0.5}]) {
        assert.notDeepEqual(video({samples: 2048, ...options}).samples, plain.samples);
    }
    assert.notDeepEqual(testCard({samples: 2048}).samples, plain.samples);
});
