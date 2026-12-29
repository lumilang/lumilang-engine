import { useState } from "react";
import { LumilangScreen } from "lumilang-engine/react";   // registers <lumilang-screen> too

type Card = { key: number; src: string; name: string; count: number };

let next = 0;
const card = (src: string, name: string, count: number): Card => ({ key: next++, src, name, count });

// Eight screens on one page, one shared engine behind them: React renders the element, the element draws.
export function App() {
  const [cards, setCards] = useState<Card[]>(() => Array.from({ length: 8 }, (_, i) => card("./counter.lumi.json", `screen ${i}`, i)));
  const [log, setLog] = useState<string[]>([]);
  const say = (text: string) => setLog((lines) => [text, ...lines].slice(0, 12));

  return (
    <>
      <p>
        <button id="bump" onClick={() => setCards((all) => all.map((c) => ({ ...c, count: c.count + 10 })))}>more</button>
        <button id="remove" onClick={() => setCards((all) => all.slice(1))}>remove the first</button>
        <button id="add-broken" onClick={() => setCards((all) => [...all, card("./broken.json", "broken", 0)])}>add a broken design</button>
        <button id="switch" onClick={() => setCards((all) => all.map((c) => (c.src.includes("counter") ? { ...c, src: "./thermostat.lumi.json" } : c)))}>switch designs</button>
      </p>
      <div id="screens">
        {cards.map((c) => (
          <LumilangScreen
            key={c.key}
            src={c.src}
            width={240}
            height={160}
            state={{ name: c.name, count: c.count, temp: 20 + c.count }}
            data-name={c.name}
            onAction={(event) => say(`${c.name} action ${event.detail.verb}`)}
            onError={(event) => say(`${c.name} error ${event.detail.code}`)}
          />
        ))}
      </div>
      <pre id="log">{log.join("\n")}</pre>
    </>
  );
}
