import "lumilang-engine/element";   // registers <lumilang-screen>
import type { LumilangScreen } from "lumilang-engine";

const screens = document.querySelector<HTMLDivElement>("#screens")!;
const log = document.querySelector<HTMLPreElement>("#log")!;
const say = (text: string) => { log.textContent = `${text}\n${log.textContent}`.split("\n").slice(0, 12).join("\n"); };

function add(src: string, state: Record<string, unknown> | null): void {
  const screen = document.createElement("lumilang-screen");   // typed: HTMLElementTagNameMap knows it
  screen.src = src;
  screen.width = 240;
  screen.height = 160;
  screen.state = state;
  screen.dataset.name = typeof state?.name === "string" ? state.name : "broken";
  screen.addEventListener("lumilang-action", (event) => say(`${screen.dataset.name} action ${event.detail.verb}`));
  screen.addEventListener("lumilang-error", (event) => say(`${screen.dataset.name} error ${event.detail.code}`));
  screens.append(screen);
}

for (let i = 0; i < 8; i++) add("./counter.lumi.json", { name: `screen ${i}`, count: i });

document.querySelector<HTMLButtonElement>("#bump")!.onclick = () => {
  for (const screen of screens.children as HTMLCollectionOf<LumilangScreen>) screen.patch({ count: Number((screen.state as { count?: number } | null)?.count ?? 0) + 10 });
};
document.querySelector<HTMLButtonElement>("#remove")!.onclick = () => screens.firstElementChild?.remove();
document.querySelector<HTMLButtonElement>("#add-broken")!.onclick = () => add("./broken.lumi.json", null);
