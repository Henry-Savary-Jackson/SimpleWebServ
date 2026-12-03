import { act, createContext, useReducer } from "react";
import type { UIFile } from "../components/directory_manager/FileElement";
import type { FileData  } from "../utils/RequestUtils";
import { webroot } from "../utils/RequestUtils";

interface FileTreeAPI {

    file_tree: { [path: string]: UIFile }
    deleteFile: (path: string) => void
    addFile: (path: string, file: FileData) => void
    addFiles: (path: string, files: FileData[]) => void
    toggleChildren: (path:string) => void
}

export var FileTreeContext = createContext<FileTreeAPI>({
    file_tree: {},
    deleteFile: (path: string) => { },
    addFile: (path: string, file: FileData) => { },
    addFiles: (path: string, files: FileData[]) => { },
    toggleChildren: (path:string) => { }
});

interface FileAction {
    path: string
    action: "FETCH" | "ADD" | "DELETE" | "TOGGLE"
    files?: UIFile[]
    filename?: string;
};

export function FileTreeProvider({ children }) {
    let [file_tree, dispatchFileTree] = useReducer((prev: { [path: string]: UIFile }, action: FileAction) => {
        prev = { ...prev } // make a copy to get a new object
        switch (action.action) {
            case "ADD":

                action.files?.forEach((file) => {
                    file = {...file}
                    const isRoot = file.file_name === "." && action.path === webroot;
                    if (file.file_name === "." && !isRoot){
                        return;
                    }
                    let file_path = `${action.path}${file.file_name === "." ? "" : "/"+file.file_name}`
                    // add to dict
                    if (isRoot){
                        file.file_name = webroot;
                        file.showChildren = true;
                    }
                    prev[file_path] = { ...file }
                    // update parent with new children
                    if (!isRoot){
                        let prevParent = prev[action.path]
                        let prevChildren = prevParent && prevParent.children;
                        prev[action.path] = { ...prevParent, children: [...new Set<string>([...(prevChildren || []), file.file_name])] }
                    }
                })
                break
            case "DELETE":
                let file = prev[action.path]
                // delete file from dict
                // update parent to no longer list child
                let parent = prev[file.full_path]
                prev[file.full_path] = { ...parent, children: parent.children.filter((name) => name === file.file_name) }
                // delete children if direcotry
                file.children.forEach((child) => {
                    delete prev[`${file.full_path}/${child}`]
                })
                delete prev[action.path]
                break;
            case "TOGGLE":
                let file_toggle = prev[action.path]
                prev[action.path] = {...file_toggle, showChildren:!file_toggle.showChildren}
                break
            default:
                break;
        }
        return prev
    }, {})


    const deleteFile = (path: string) => {
        dispatchFileTree({ action: "DELETE", path: path })
    }
    const addFiles = (path: string, files: FileData[]) => {
        dispatchFileTree({
            action: "ADD", path: path, files: files.map((f) => {
                return { ...f, children: [], full_path: `${path}/${f.file_name}`, showChildren:false }
            }
            )
        })
    }

    const addFile = (path: string, file: FileData) => { addFiles(path, [file]) }

    const toggleChildren = (path: string) => {dispatchFileTree({action:"TOGGLE", path:path})}


    return <FileTreeContext.Provider value={{ addFiles, addFile, file_tree, deleteFile, toggleChildren }}>
        {children}
    </FileTreeContext.Provider>



}
