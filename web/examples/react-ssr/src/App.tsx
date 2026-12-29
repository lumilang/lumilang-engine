import { useState } from "react";
import { LumilangScreen } from "lumilang-engine/react";

// Rendered on a server, then hydrated: the component gives the element its values and its listener after hydration.
export function App() {
  const [count, setCount] = useState(3);
  const [log, setLog] = useState("");
  const [renders, setRenders] = useState(1);
  return (
    <>
      <LumilangScreen src="./counter.lumi.json" width={240} height={160} state={{ name: "from the server", count }}
        onAction={(event) => { setLog(event.detail.verb); setCount((n) => n + 1); }} />
      <button id="again" onClick={() => setRenders((n) => n + 1)}>Rendered {renders} times</button>
      <pre id="log">{log}</pre>
    </>
  );
}
