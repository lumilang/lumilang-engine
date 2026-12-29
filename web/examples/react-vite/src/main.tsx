import { StrictMode } from "react";
import { createRoot } from "react-dom/client";
import "lumilang-engine/element";   // registers <lumilang-screen>
import type {} from "lumilang-engine/react";   // types only: <lumilang-screen> in JSX; nothing of it is in the bundle
import { App } from "./App";

createRoot(document.getElementById("root")!).render(<StrictMode><App /></StrictMode>);
