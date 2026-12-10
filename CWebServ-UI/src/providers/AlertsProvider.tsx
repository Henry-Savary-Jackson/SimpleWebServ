import { act, createContext, useReducer, useState, type AnyActionArg } from "react";
import { v4 } from "uuid";

export interface UIAlertContext {
    alerts:UIAlert[]
    addAlert : (message:string, type : "SUCCESS"|"ERROR")=>void
    removeAlert : (id:string)=>void
}

export interface UIAlert {
    id: string
    message:string
    type : "SUCCESS"| "ERROR"
    show:boolean
}

export var AlertsContext =createContext<UIAlertContext>({
    alerts:[],
    addAlert : ()=>{},
    removeAlert : ()=>{}
})

interface AlertAction {
    action: "ADD" | "REMOVE"
    id?: string
    message?:string
    type?:"SUCCESS"|"ERROR"
}

export function AlertsProvider({children}){
    const [alerts, dispatchAlert] = useReducer((prevState:UIAlert[], action:AlertAction)=>{
        switch (action.action){
            case "ADD":
                return [...prevState, {id:action.id || v4(), message:action.message, type:action.type, show:true}]
            case "REMOVE":
                return prevState.map((a)=> a.id === action.id ? {...a, show:false} : a)
            default:
                return prevState
        }
    },[])

    const addAlert = (message:string, type : "SUCCESS"|"ERROR")=>{dispatchAlert({action:"ADD", message, type})}
    const removeAlert = (id:string)=>{dispatchAlert({action:"REMOVE", id})}

    return <AlertsContext.Provider value={{alerts, addAlert, removeAlert}}>
        {children}
    </AlertsContext.Provider>
}
