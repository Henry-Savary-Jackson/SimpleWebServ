import { createContext, useState } from "react";

export interface UIAlertContext {
    alerts:UIAlert[]
    addAlert : (message:string, type : "SUCCESS"|"ERROR")=>void
}

export interface UIAlert {
    message:string
    type : "SUCCESS"| "ERROR"
}

export var AlertsContext =createContext<UIAlertContext>({
    alerts:[],
    addAlert : ()=>{}
})

export function AlertsProvider({children}){
    const [alerts, setAlerts] = useState([])

    const addAlert = (message:string, type : "SUCCESS"|"ERROR")=>{setAlerts([...alerts, {message, type}])}

    return <AlertsContext.Provider value={{alerts, addAlert}}>
        {children}
    </AlertsContext.Provider>
}
