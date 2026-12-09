import { act, createContext, useReducer } from "react";
import type { FileData } from "../utils/RequestUtils";
import { webroot } from "../utils/RequestUtils";
import { v4 } from 'uuid'
import { Provider } from "react-redux";
import { store } from "../redux/store";
import { useAppDispatch } from "../redux/hooks";
import { add, delFile, rename, toggle } from "../redux/fileSlice";

interface FileTreeAPI {
    deleteFile: (path: string[]) => void
    addFile: (path: string[], file: FileData) => void
    addFiles: (path: string[], files: FileData[]) => void
    toggleChildren: (path: string[]) => void
    renameFile: (path: string[], new_name: string, new_mod_time: number) => void
}

export var FileTreeContext = createContext<FileTreeAPI>({
    deleteFile: (path: string[]) =>  {},
    addFile: (path: string[], file: FileData) => {},
    addFiles: (path: string[], files: FileData[]) => {},
    toggleChildren: (path: string[]) => {},
    renameFile: (path: string[], new_name: string, new_mod_time: number) => {}
})

export function FileTreeProvider({ children }) {
    const dispatch  = useAppDispatch()
    const deleteFile = (path: string[]) => {dispatch(delFile({path}))}
    const addFile = (path: string[], file: FileData) => { dispatch(add({path:path, files:[file]})) }
    const addFiles = (path: string[], files: FileData[]) => {dispatch(add({path:path, files:files})) }
    const toggleChildren = (path: string[]) => { dispatch(toggle({path}))}
    const renameFile = (path: string[], new_name: string, new_mod_time: number) => { dispatch(rename({path:path, filename:new_name, mod_time:new_mod_time})) }

    return <Provider store={store}>
        <FileTreeContext.Provider value={{ addFiles, addFile, deleteFile, toggleChildren, renameFile }}>
            {children}
        </FileTreeContext.Provider>
    </Provider>



}
