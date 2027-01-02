/** <LumilangScreen> for React 18 and 19, and the types of the bare <lumilang-screen> tag in JSX. Importing this file registers the element.
 * Use the component: the bare tag gets its `state`, `document` and listeners from React 19 only, and not on markup a server rendered. */
import type { CSSProperties, ForwardRefExoticComponent, ReactNode, Ref, RefAttributes } from "react";
import type { Action, DesignSource, LumilangScreen as LumilangScreenElement, ScreenError, Values } from "./index.js";

export interface LumilangScreenComponentProps {
    src?: string;
    /** The design as text, an object or bytes; wins over `src`. */
    document?: DesignSource | null;
    /** The values the design reads; a new object replaces them. */
    state?: Values | string | null;
    theme?: string;
    width?: number | string;
    height?: number | string;
    dpi?: number | string;
    shape?: "rect" | "round";
    engine?: "shared" | "own";
    loading?: "eager" | "visible" | "idle";
    swipe?: "off";
    onReady?: (event: CustomEvent<{ ms: number }>) => void;
    onAction?: (event: CustomEvent<Action>) => void;
    onFrame?: (event: CustomEvent<{ ms: number; first: boolean }>) => void;
    onError?: (event: CustomEvent<ScreenError>) => void;
    className?: string;
    style?: CSSProperties;
    slot?: string;
    id?: string;
    title?: string;
    role?: string;
    tabIndex?: number;
    children?: ReactNode;
    [data: `data-${string}` | `aria-${string}`]: unknown;
}
export const LumilangScreen: ForwardRefExoticComponent<LumilangScreenComponentProps & RefAttributes<LumilangScreenElement>>;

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
    swipe?: "off";
    "onlumilang-ready"?: (event: CustomEvent<{ ms: number }>) => void;
    "onlumilang-action"?: (event: CustomEvent<Action>) => void;
    "onlumilang-frame"?: (event: CustomEvent<{ ms: number; first: boolean }>) => void;
    "onlumilang-error"?: (event: CustomEvent<ScreenError>) => void;
    ref?: Ref<LumilangScreenElement>;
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
