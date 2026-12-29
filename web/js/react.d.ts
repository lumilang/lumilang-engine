/** Types only: <lumilang-screen> in JSX for React 19 and 18.3. The package imports nothing from React.
 * In React 19 `state` and `document` reach the element as properties and `onlumilang-action` is a listener; React 18 sets attributes only. */
import type { CSSProperties, ReactNode, Ref } from "react";
import type { Action, DesignSource, LumilangScreen, ScreenError, Values } from "./index.js";

export interface LumilangScreenProps {
    src?: string;
    document?: DesignSource;
    state?: Values | string;
    theme?: string;
    width?: number | string;
    height?: number | string;
    dpi?: number | string;
    shape?: "rect" | "round";
    engine?: "shared" | "own";
    loading?: "eager" | "visible" | "idle";
    "onlumilang-ready"?: (event: CustomEvent<{ ms: number }>) => void;
    "onlumilang-action"?: (event: CustomEvent<Action>) => void;
    "onlumilang-frame"?: (event: CustomEvent<{ ms: number; first: boolean }>) => void;
    "onlumilang-error"?: (event: CustomEvent<ScreenError>) => void;
    ref?: Ref<LumilangScreen>;
    className?: string;
    style?: CSSProperties;
    slot?: string;
    id?: string;
    key?: string | number;
    children?: ReactNode;
}

declare module "react" {
    namespace JSX {
        interface IntrinsicElements { "lumilang-screen": LumilangScreenProps }
    }
}
declare module "react/jsx-runtime" {
    namespace JSX {
        interface IntrinsicElements { "lumilang-screen": LumilangScreenProps }
    }
}
declare module "react/jsx-dev-runtime" {
    namespace JSX {
        interface IntrinsicElements { "lumilang-screen": LumilangScreenProps }
    }
}
