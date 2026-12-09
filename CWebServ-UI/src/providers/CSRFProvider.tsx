import { createContext, useEffect, useState } from "react";
import { getCSRF } from "../utils/RequestUtils"

var CSRFContext = createContext<string>("")




function CSRFProvider({ children }) {
    let [csrf, setCSRF] = useState("")

    useEffect(() => {
        let isAborted = false;
        getCSRF().then((csrf) => {
            if (isAborted) return
            setCSRF(csrf)
        }).catch((e) => console.error(e, "failed to get csrf"))
        return () => { isAborted = true }
    }, []);

    return <CSRFContext.Provider value={csrf}>
        {children}
    </CSRFContext.Provider>

}

export { CSRFProvider, CSRFContext };
