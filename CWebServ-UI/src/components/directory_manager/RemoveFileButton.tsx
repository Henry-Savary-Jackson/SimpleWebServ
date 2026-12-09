import { useContext } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Button } from "react-bootstrap"
import { deleteFile } from "../../utils/RequestUtils"
import useFileTree from "../../hooks/useFileTree"


export default function RemoveFileButton({ filePath }) {
    const {  deleteFile:delFileLocal  } = useFileTree()

    return <Button onClick={(e) => {
        e.stopPropagation()
        delFileLocal(filePath)
        deleteFile(filePath);
    }}>X</Button>

}
