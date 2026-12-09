import { createContext, useState } from "react";
import { webroot } from "../utils/RequestUtils";
import AddFileForm from "../components/directory_manager/AddFileForm";

export interface FileModalAPI {
    current_path: string[],
    current_name:string
    show:boolean,
    showModal: (current_path: string[], current_name?:string) => void
    hideModal: () => void
}

export var FileModalContext = createContext<FileModalAPI>({
    current_path: [],
    current_name : "",
    show:false,
    showModal: (current_path: string[], current_name?:string) => { },
    hideModal: () => { },
})

export function AddFileModalProvider({children}){
    const [path, setPath] = useState([])
    const [show, setShow] = useState(false)
    const [name, setName] = useState("")

    const showModal = (current_path: string[], current_name?:string) =>{setShow(true); setPath([...current_path]); setName(current_name)}
    const hideModal = ()=>{setShow(false); setPath([])}



    return <FileModalContext.Provider value={{current_path:path,show,current_name:name , showModal, hideModal}}>
        {children}
    </FileModalContext.Provider>
}
