"use client";
/* <LumilangScreen> for React 18 and 19: the element with its values, its design and its listeners set after React has the element. React sets
 * none of them on markup a server rendered (it hydrates attributes only) and says nothing, so the bare tag would draw no values and hear no tap.
 * The only file of the package that imports React. @req WEB-141 */
import { createElement, forwardRef, useEffect, useImperativeHandle, useLayoutEffect, useRef } from "react";
import "./element-define.js";

const EVENTS = { onReady: "lumilang-ready", onAction: "lumilang-action", onFrame: "lumilang-frame", onError: "lumilang-error" };
const useCommitted = typeof window === "undefined" ? useEffect : useLayoutEffect;   // React 18 warns of a layout effect on a server
/** One text per design: an object written into the JSX is a new one at every render, and the design is drawn again only when it is another. */
const textOf = (design) => design == null || typeof design === "string" || design instanceof Uint8Array ? design : JSON.stringify(design);

export const LumilangScreen = forwardRef(function LumilangScreen({ document, state, className, onReady, onAction, onFrame, onError, ...attributes }, ref) {
    const element = useRef(null), heard = useRef({}), given = useRef({});
    useImperativeHandle(ref, () => element.current, []);
    useCommitted(() => {
        heard.current = { onReady, onAction, onFrame, onError };
        const design = textOf(document), last = given.current;
        if (state !== last.state) element.current.state = state;   // before the design, so that its first picture has them
        if (design !== last.design) element.current.document = design;
        given.current = { state, design };
    });
    // Each kind is listened to while there is a handler for it: the element counts its frames only for a listener.
    for (const [prop, type] of Object.entries(EVENTS)) {
        const wanted = !!{ onReady, onAction, onFrame, onError }[prop];
        useCommitted(() => {
            if (!wanted) return undefined;
            const target = element.current, hear = (event) => heard.current[prop]?.(event);
            target.addEventListener(type, hear);
            return () => target.removeEventListener(type, hear);
        }, [wanted]);
    }
    // The element writes `status` on itself, perhaps before React hydrates: that is no mismatch.
    return createElement("lumilang-screen", { ...attributes, class: className, ref: element, suppressHydrationWarning: true });
});
